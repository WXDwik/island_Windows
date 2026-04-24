import argparse
import json
import os
import socket
import threading
import time
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Dict, Any, Iterable, Optional

import psutil


CPP_BRIDGE_HOST = "127.0.0.1"
CPP_BRIDGE_PORT = 18901
HOOK_SERVER_PORT = 18900
ACTIVE_FILE_WINDOW_SEC = 30
STUCK_AFTER_SEC = 20
IDLE_AFTER_FINISH_SEC = 12
CLI_CLOSE_GRACE_SEC = 6
CLI_RECENT_WINDOW_SEC = 600
VSCODE_CLOSE_GRACE_SEC = 10
SOURCE_UNKNOWN = "codex-unknown"
DEBUG_LOG = Path(__file__).resolve().parent.parent / "logs" / "codex-watch.log"


def append_debug(message: str) -> None:
    try:
        DEBUG_LOG.parent.mkdir(parents=True, exist_ok=True)
        ts = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        with DEBUG_LOG.open("a", encoding="utf-8") as f:
            f.write(f"[{ts}] {message}\n")
    except OSError:
        pass


def _extract(payload: Dict[str, Any], *keys: str, default: str = "") -> str:
    for k in keys:
        v = payload.get(k)
        if isinstance(v, str) and v.strip():
            return v
    return default


def normalize_event(payload: Dict[str, Any]) -> Dict[str, Any]:
    event = _extract(payload, "hook_event_name", "event", default="Unknown")
    source = _extract(payload, "agent_type", "source", default="unknown").lower()
    session_id = _extract(payload, "session_id", default="")
    message = _extract(payload, "message", "title", default="")
    explicit_status = _extract(payload, "status", default="").lower()

    status_map = {
        "sessionstart": "thinking",
        "userpromptsubmit": "thinking",
        "pretooluse": "waiting",
        "posttooluse": "thinking",
        "notification": "waiting",
        "stop": "done",
        "done": "done",
        "error": "error",
    }
    event_key = event.lower()
    allowed_status = {"idle", "thinking", "finish", "done", "waiting", "attention", "error", "closed"}
    if explicit_status in allowed_status:
        status = explicit_status
    else:
        status = status_map.get(event_key, "thinking")
    requires_attention = bool(payload.get("requires_attention", False)) or status in ("waiting", "attention")

    return {
        "source": source or "unknown",
        "event": event_key,
        "status": status,
        "session_id": session_id,
        "message": message,
        "requires_attention": requires_attention,
    }


def send_to_cpp_bridge(event: Dict[str, Any]) -> None:
    line = json.dumps(event, ensure_ascii=False) + "\n"
    with socket.create_connection((CPP_BRIDGE_HOST, CPP_BRIDGE_PORT), timeout=1.0) as sock:
        sock.sendall(line.encode("utf-8"))


class CodexSessionWatcher:
    def __init__(
        self,
        sessions_root: Path,
        stop_event: threading.Event,
        forward_vscode_events: bool = True,
    ) -> None:
        self.sessions_root = sessions_root
        self.stop_event = stop_event
        self.forward_vscode_events = forward_vscode_events
        self.offsets: Dict[Path, int] = {}
        self.remainders: Dict[Path, str] = {}
        self.path_source: Dict[Path, str] = {}
        self.path_cwd: Dict[Path, str] = {}
        self.path_source_final: Dict[Path, bool] = {}
        self.session_last_seen: Dict[str, float] = {}
        self.session_last_status: Dict[str, str] = {}
        self.session_source: Dict[str, str] = {}
        self.session_cwd: Dict[str, str] = {}
        self.session_source_locked: Dict[str, bool] = {}
        self.session_closed: set[str] = set()
        self.session_seen_live_cli: Dict[str, bool] = {}
        self.thread: Optional[threading.Thread] = None

    def _debug(self, message: str) -> None:
        append_debug(message)

    def start(self) -> None:
        self.thread = threading.Thread(target=self._loop, daemon=True)
        self.thread.start()

    def join(self, timeout: float = 1.0) -> None:
        if self.thread:
            self.thread.join(timeout=timeout)

    def _iter_session_files(self) -> Iterable[Path]:
        if not self.sessions_root.exists():
            return []
        return self.sessions_root.rglob("rollout-*.jsonl")

    def _session_id_from_path(self, path: Path) -> str:
        stem = path.stem
        if stem.startswith("rollout-"):
            return stem[len("rollout-") :]
        return stem

    def _touch_session(self, session_id: str, status: str) -> None:
        self.session_last_seen[session_id] = time.time()
        self.session_last_status[session_id] = status

    def _mark_activity(self, session_id: str) -> None:
        if session_id:
            self.session_last_seen[session_id] = time.time()

    def _emit(self, event: Dict[str, Any]) -> None:
        if str(event.get("source", "")) == SOURCE_UNKNOWN:
            return
        sid = str(event.get("session_id", ""))
        source = str(event.get("source", ""))
        status = str(event.get("status", ""))
        if source == "codex-vscode" and not self.forward_vscode_events:
            return
        if sid and not str(event.get("project_path", "")):
            event["project_path"] = self.session_cwd.get(sid, "")

        known_source = self.session_source.get(sid)
        if sid and known_source and source != known_source and self.session_source_locked.get(sid, False):
            event["source"] = known_source
            source = known_source

        try:
            send_to_cpp_bridge(event)
        except Exception:
            return
        if sid and source:
            if sid not in self.session_source or not self.session_source_locked.get(sid, False):
                self.session_source[sid] = str(source)
        if sid and status:
            self._touch_session(sid, status)
        if sid and status and status != "closed":
            self.session_closed.discard(sid)
        if status in ("thinking", "finish", "waiting", "error"):
            self._debug(
                f"emit source={source} sid={sid} status={status} event={event.get('event','')} msg={event.get('message','')}"
            )
        elif status == "closed":
            self._debug(f"emit source={source} sid={sid} status=closed")

    def _source_from_meta(self, raw_source: str) -> str:
        s = (raw_source or "").strip().lower()
        if s == "vscode":
            return "codex-vscode"
        if s == "cli":
            return "codex-cli"
        return SOURCE_UNKNOWN

    def _source_from_originator(self, originator: str) -> str:
        s = (originator or "").strip().lower()
        if not s:
            return SOURCE_UNKNOWN
        if "vscode" in s or "desktop" in s:
            return "codex-vscode"
        if "tui" in s or s == "codex":
            return "codex-cli"
        return SOURCE_UNKNOWN

    def _read_profile(self, path: Path) -> tuple[str, str]:
        if self.path_source_final.get(path, False):
            return self.path_source[path], self.path_cwd.get(path, "")

        source = self.path_source.get(path, SOURCE_UNKNOWN)
        cwd = ""
        final = False
        try:
            with path.open("r", encoding="utf-8", errors="ignore") as f:
                for _ in range(512):
                    line = f.readline()
                    if not line:
                        break
                    line = line.strip()
                    if not line:
                        continue
                    try:
                        obj = json.loads(line)
                    except json.JSONDecodeError:
                        continue
                    top_type = obj.get("type")
                    payload = obj.get("payload") or {}
                    if top_type == "session_meta":
                        candidate = self._source_from_meta(str(payload.get("source", "")))
                        if candidate == SOURCE_UNKNOWN:
                            candidate = self._source_from_originator(str(payload.get("originator", "")))
                        if candidate != SOURCE_UNKNOWN:
                            source = candidate
                            final = True
                        cwd_val = str(payload.get("cwd", "")).strip()
                        if cwd_val:
                            cwd = cwd_val
                    if final:
                        break
        except OSError:
            pass

        # Allow upgrading from provisional CLI to final VSCode if later metadata appears.
        prev = self.path_source.get(path, SOURCE_UNKNOWN)
        if prev == "codex-cli" and source == "codex-vscode":
            final = True

        prev_source = self.path_source.get(path, SOURCE_UNKNOWN)
        prev_final = self.path_source_final.get(path, False)
        self.path_source[path] = source
        self.path_cwd[path] = cwd
        self.path_source_final[path] = final
        if source != prev_source or (source != SOURCE_UNKNOWN and final and not prev_final):
            self._debug(
                f"profile file={path.name} source={source} final={final} cwd={cwd}"
            )
        return source, cwd

    def _send_idle_if_needed(self) -> None:
        now = time.time()

        for sid, seen in list(self.session_last_seen.items()):
            elapsed = now - seen
            current = self.session_last_status.get(sid)
            source = self.session_source.get(sid, "codex-cli")
            project_path = self.session_cwd.get(sid, "")

            # If thinking for too long without new events, surface manual intervention signal.
            if current == "thinking" and elapsed >= STUCK_AFTER_SEC:
                self._emit(
                    {
                        "source": source,
                        "event": "stuck",
                        "status": "waiting",
                        "session_id": sid,
                        "project_path": project_path,
                        "message": "No updates, check manually",
                        "requires_attention": True,
                    }
                )
                continue

            if current not in ("finish", "done", "error"):
                continue

            if elapsed < IDLE_AFTER_FINISH_SEC:
                continue
            self._emit(
                {
                    "source": source,
                    "event": "idle",
                    "status": "idle",
                    "session_id": sid,
                    "project_path": project_path,
                    "message": "Session idle",
                    "requires_attention": False,
                }
            )

    def _norm_path(self, value: str) -> str:
        if not value:
            return ""
        try:
            return os.path.normcase(os.path.normpath(value))
        except Exception:
            return value.strip().lower()

    def _is_cli_process(self, info: Dict[str, Any]) -> bool:
        name = str(info.get("name", "")).lower()
        exe = str(info.get("exe", "")).lower().replace("/", "\\")
        cmdline = info.get("cmdline") or []
        cmd = " ".join(str(x) for x in cmdline).lower().replace("/", "\\")

        if name == "node.exe" and "@openai\\codex\\bin\\codex.js" in cmd:
            return True

        if name != "codex.exe":
            return False
        if "app-server" in cmd:
            return False
        if "\\.vscode\\extensions\\openai.chatgpt" in exe:
            return False
        if "windowsapps\\openai.codex" in exe:
            return False
        if "@openai\\codex-win32-x64\\vendor" in exe or "@openai\\codex\\" in exe:
            return True
        return False

    def _is_vscode_backend_process(self, info: Dict[str, Any]) -> bool:
        name = str(info.get("name", "")).lower()
        if name != "codex.exe":
            return False
        exe = str(info.get("exe", "")).lower().replace("/", "\\")
        cmdline = info.get("cmdline") or []
        cmd = " ".join(str(x) for x in cmdline).lower().replace("/", "\\")
        if "app-server" not in cmd:
            return False
        if "\\.vscode\\extensions\\openai.chatgpt" in exe or "\\.vscode\\extensions\\openai.chatgpt" in cmd:
            return True
        return False

    def _is_vscode_window_process(self, info: Dict[str, Any]) -> bool:
        name = str(info.get("name", "")).lower()
        if name not in ("code.exe", "code - insiders.exe"):
            return False
        cmdline = info.get("cmdline") or []
        cmd = " ".join(str(x) for x in cmdline).lower().replace("/", "\\")
        if "--type=renderer" not in cmd:
            return False
        return "--vscode-window-config=" in cmd

    def _collect_runtime_presence(self) -> tuple[set[str], bool, bool]:
        cli_cwds: set[str] = set()
        vscode_backend_alive = False
        vscode_window_alive = False
        for proc in psutil.process_iter(["name", "exe", "cmdline"]):
            try:
                info = proc.info
                if self._is_vscode_backend_process(info):
                    vscode_backend_alive = True
                if self._is_vscode_window_process(info):
                    vscode_window_alive = True
                if not self._is_cli_process(info):
                    continue
                cwd = ""
                try:
                    cwd = proc.cwd() or ""
                except (psutil.NoSuchProcess, psutil.AccessDenied, psutil.ZombieProcess):
                    cwd = ""
                norm = self._norm_path(cwd)
                if norm:
                    cli_cwds.add(norm)
            except (psutil.NoSuchProcess, psutil.AccessDenied, psutil.ZombieProcess):
                continue
            except Exception:
                continue
        return cli_cwds, vscode_backend_alive, vscode_window_alive

    def _send_closed_if_needed(self) -> None:
        now = time.time()
        live_cli_cwds, vscode_backend_alive, vscode_window_alive = self._collect_runtime_presence()

        # Mark sessions that have been backed by a real CLI process at least once.
        for sid, source in list(self.session_source.items()):
            if source != "codex-cli":
                continue
            norm_cwd = self._norm_path(self.session_cwd.get(sid, ""))
            if norm_cwd and norm_cwd in live_cli_cwds:
                self.session_seen_live_cli[sid] = True

        for sid, source in list(self.session_source.items()):
            if source != "codex-cli":
                continue
            if sid in self.session_closed:
                continue

            # Prevent VSCode-only sessions (misclassified as CLI) from being auto-closed.
            if not self.session_seen_live_cli.get(sid, False):
                continue
            cwd = self.session_cwd.get(sid, "")
            norm_cwd = self._norm_path(cwd)
            if not norm_cwd:
                continue

            # Ignore historical sessions; only recently active sessions are eligible to auto-close.
            last_seen = self.session_last_seen.get(sid, 0.0)
            if now - last_seen > CLI_RECENT_WINDOW_SEC:
                continue

            # If a VSCode task is active on the same path, do not let CLI close remove the merged card.
            has_vscode_same_path = False
            for other_sid, other_source in self.session_source.items():
                if other_source != "codex-vscode" or other_sid in self.session_closed:
                    continue
                other_path = self._norm_path(self.session_cwd.get(other_sid, ""))
                if other_path and other_path == norm_cwd:
                    has_vscode_same_path = True
                    break
            if has_vscode_same_path:
                continue

            if norm_cwd in live_cli_cwds:
                continue

            if now - last_seen < CLI_CLOSE_GRACE_SEC:
                continue

            self.session_closed.add(sid)
            self._emit(
                {
                    "source": "codex-cli",
                    "event": "closed",
                    "status": "closed",
                    "session_id": sid,
                    "project_path": cwd,
                    "message": "CLI closed",
                    "requires_attention": False,
                }
            )

        for sid, source in list(self.session_source.items()):
            if source != "codex-vscode":
                continue
            if sid in self.session_closed:
                continue
            if vscode_backend_alive and vscode_window_alive:
                continue

            last_seen = self.session_last_seen.get(sid, 0.0)
            if now - last_seen < VSCODE_CLOSE_GRACE_SEC:
                continue

            cwd = self.session_cwd.get(sid, "")
            self.session_closed.add(sid)
            close_message = "VSCode closed" if not vscode_window_alive else "VSCode backend stopped"
            self._emit(
                {
                    "source": "codex-vscode",
                    "event": "closed",
                    "status": "closed",
                    "session_id": sid,
                    "project_path": cwd,
                    "message": close_message,
                    "requires_attention": False,
                }
            )

    def _loop(self) -> None:
        while not self.stop_event.is_set():
            for path in self._iter_session_files():
                try:
                    stat = path.stat()
                    size = stat.st_size
                except OSError:
                    continue

                if path not in self.offsets:
                    source, cwd = self._read_profile(path)
                    self.offsets[path] = size
                    self.remainders[path] = ""
                    sid = self._session_id_from_path(path)
                    self.session_source.setdefault(sid, source)
                    if cwd:
                        self.session_cwd[sid] = cwd
                    if time.time() - stat.st_mtime >= ACTIVE_FILE_WINDOW_SEC:
                        continue

                # Re-evaluate source while profile is not final; may upgrade CLI -> VSCode.
                source, cwd = self._read_profile(path)

                if size < self.offsets[path]:
                    self.offsets[path] = 0
                    self.remainders[path] = ""

                if size == self.offsets[path]:
                    continue

                try:
                    with path.open("rb") as f:
                        f.seek(self.offsets[path])
                        chunk = f.read(size - self.offsets[path])
                        self.offsets[path] = size
                except OSError:
                    continue

                text = self.remainders.get(path, "") + chunk.decode("utf-8", errors="ignore")
                lines = text.splitlines(keepends=False)
                if text and not text.endswith("\n"):
                    self.remainders[path] = lines[-1] if lines else text
                    lines = lines[:-1]
                else:
                    self.remainders[path] = ""

                sid = self._session_id_from_path(path)
                source = self.path_source.get(path, SOURCE_UNKNOWN)
                cwd = self.path_cwd.get(path, "")
                if cwd:
                    self.session_cwd[sid] = cwd
                if source != SOURCE_UNKNOWN:
                    if sid not in self.session_source or self.path_source_final.get(path, False):
                        self.session_source[sid] = source
                    if self.path_source_final.get(path, False):
                        self.session_source_locked[sid] = True
                for line in lines:
                    self._mark_activity(sid)
                    event = self._map_codex_line(line, sid, source, self.session_cwd.get(sid, ""))
                    if event:
                        self._emit(event)

            self._send_idle_if_needed()
            self._send_closed_if_needed()
            self.stop_event.wait(0.8)

    def _short_command(self, payload: Dict[str, Any]) -> str:
        cmd = payload.get("command")
        if isinstance(cmd, list) and cmd:
            if len(cmd) > 4:
                return " ".join(str(x) for x in cmd[:4]) + " ..."
            return " ".join(str(x) for x in cmd)
        if isinstance(cmd, str):
            return cmd[:80]
        return "command"

    def _map_codex_line(
        self,
        line: str,
        session_id: str,
        source: str,
        project_path: str,
    ) -> Optional[Dict[str, Any]]:
        try:
            obj = json.loads(line)
        except json.JSONDecodeError:
            return None

        top_type = obj.get("type", "")
        payload = obj.get("payload") or {}

        base = {
            "source": source,
            "session_id": session_id,
            "project_path": project_path,
            "requires_attention": False,
        }

        if top_type == "event_msg":
            event_type = str(payload.get("type", "")).lower()

            if event_type in ("task_started", "user_message"):
                return {
                    **base,
                    "event": "thinking",
                    "status": "thinking",
                    "message": "Thinking",
                }

            if event_type == "task_complete":
                return {
                    **base,
                    "event": "finish",
                    "status": "finish",
                    "message": "Finish",
                }

            if event_type == "exec_command_begin":
                return {
                    **base,
                    "event": "command_begin",
                    "status": "thinking",
                    "message": f"Run: {self._short_command(payload)}",
                }

            if event_type == "exec_command_end":
                exit_code = payload.get("exit_code")
                status_flag = str(payload.get("status", "")).lower()
                if status_flag == "failed" or (isinstance(exit_code, int) and exit_code != 0):
                    return {
                        **base,
                        "event": "error",
                        "status": "error",
                        "message": f"Command failed ({exit_code})",
                    }
                return {
                    **base,
                    "event": "command_end",
                    "status": "thinking",
                    "message": "Command completed",
                }

            if event_type in ("turn_completed", "turn_complete", "response_completed"):
                return {
                    **base,
                    "event": "finish",
                    "status": "finish",
                    "message": "Finish",
                }

        if top_type == "response_item":
            item_type = str(payload.get("type", "")).lower()

            if item_type == "function_call":
                name = str(payload.get("name", "tool"))
                return {
                    **base,
                    "event": "tool_call",
                    "status": "thinking",
                    "message": f"Tool: {name}",
                }

            if item_type == "reasoning":
                return {
                    **base,
                    "event": "thinking",
                    "status": "thinking",
                    "message": "Thinking",
                }

            if item_type == "message":
                return {
                    **base,
                    "event": "streaming_message",
                    "status": "thinking",
                    "message": "Streaming response",
                }

        return None


class VscodeCodexLogWatcher:
    def __init__(self, logs_roots: list[Path], stop_event: threading.Event) -> None:
        self.logs_roots = logs_roots
        self.stop_event = stop_event
        self.offsets: Dict[Path, int] = {}
        self.remainders: Dict[Path, str] = {}
        self.thread: Optional[threading.Thread] = None
        self.last_stream_seen: float = 0.0
        self.current_status: str = "idle"
        self.session_id = "vscode-codex-runtime"
        self.last_scan_log: float = 0.0
        self.stream_hits: list[float] = []

    def _is_actionable_error(self, line_lower: str) -> bool:
        if " [error] " not in line_lower:
            return False

        noisy_error_tokens = (
            "local-environments is not supported in the extension",
            "codex_analytics::client",
            "analytics-events",
            "403 forbidden",
            "worker_rpc_response_error",
            "startup remote plugin sync failed",
            "failed to warm featured plugin ids cache",
        )
        for token in noisy_error_tokens:
            if token in line_lower:
                return False

        critical_tokens = (
            "panic",
            "fatal",
            "unhandled",
            "traceback",
            "exception",
            "connection refused",
            "request timed out",
            "thread-stream",
            "stream failed",
            "authentication failed",
            "unauthorized",
        )
        for token in critical_tokens:
            if token in line_lower:
                return True

        return False

    def start(self) -> None:
        self.thread = threading.Thread(target=self._loop, daemon=True)
        self.thread.start()
        roots = ", ".join(str(p) for p in self.logs_roots)
        append_debug(f"vscode-watch start roots=[{roots}]")

    def join(self, timeout: float = 1.0) -> None:
        if self.thread:
            self.thread.join(timeout=timeout)

    def _iter_log_files(self) -> Iterable[Path]:
        seen: set[Path] = set()
        for root in self.logs_roots:
            if not root.exists():
                continue
            for p in root.glob("*/window*/exthost/openai.chatgpt/Codex.log"):
                if p in seen:
                    continue
                seen.add(p)
                yield p

    def _emit(self, status: str, event: str, message: str, requires_attention: bool = False) -> None:
        try:
            send_to_cpp_bridge(
                {
                    "source": "codex-vscode",
                    "event": event,
                    "status": status,
                    "session_id": self.session_id,
                    "project_path": "",
                    "message": message,
                    "requires_attention": requires_attention,
                }
            )
            append_debug(f"vscode emit status={status} event={event} msg={message}")
        except Exception:
            return

    def _loop(self) -> None:
        while not self.stop_event.is_set():
            log_files = list(self._iter_log_files())
            now = time.time()
            if now - self.last_scan_log >= 15.0:
                self.last_scan_log = now
                append_debug(f"vscode-watch files={len(log_files)}")

            for path in log_files:
                try:
                    size = path.stat().st_size
                except OSError:
                    continue

                if path not in self.offsets:
                    # Start from EOF to avoid replaying old logs as active tasks.
                    self.offsets[path] = size
                    self.remainders[path] = ""
                    continue

                if size < self.offsets[path]:
                    self.offsets[path] = 0
                    self.remainders[path] = ""

                if size == self.offsets[path]:
                    continue

                try:
                    with path.open("rb") as f:
                        f.seek(self.offsets[path])
                        chunk = f.read(size - self.offsets[path])
                        self.offsets[path] = size
                except OSError:
                    continue

                text = self.remainders.get(path, "") + chunk.decode("utf-8", errors="ignore")
                lines = text.splitlines(keepends=False)
                if text and not text.endswith("\n"):
                    self.remainders[path] = lines[-1] if lines else text
                    lines = lines[:-1]
                else:
                    self.remainders[path] = ""

                for line in lines:
                    l = line.lower()
                    if "thread-stream-state-changed" in l:
                        now_ts = time.time()
                        self.stream_hits = [t for t in self.stream_hits if now_ts - t <= 1.8]
                        self.stream_hits.append(now_ts)
                        if self.current_status == "thinking":
                            self.last_stream_seen = now_ts
                        elif len(self.stream_hits) >= 2:
                            self.last_stream_seen = now_ts
                            self.current_status = "thinking"
                            self._emit("thinking", "thinking", "Thinking")
                    elif self._is_actionable_error(l):
                        self.current_status = "error"
                        self._emit("error", "error", "VSCode Codex error", requires_attention=True)

            now = time.time()
            if self.current_status == "thinking" and self.last_stream_seen and now - self.last_stream_seen >= 4.0:
                self.current_status = "finish"
                self._emit("finish", "finish", "Finish")
            elif self.current_status == "finish" and self.last_stream_seen and now - self.last_stream_seen >= 10.0:
                self.current_status = "idle"
                self.stream_hits = []
                self._emit("idle", "idle", "Session idle")

            self.stop_event.wait(0.6)


class HookHandler(BaseHTTPRequestHandler):
    def do_POST(self) -> None:
        if self.path not in ("/hooks/event", "/hooks/permission"):
            self.send_response(404)
            self.end_headers()
            return

        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length) if length > 0 else b"{}"
        try:
            payload = json.loads(raw.decode("utf-8"))
        except Exception:
            payload = {}

        event = normalize_event(payload)
        if self.path == "/hooks/permission":
            event["event"] = "permission"
            event["status"] = "waiting"
            event["requires_attention"] = True

        try:
            send_to_cpp_bridge(event)
        except Exception as exc:
            self.send_response(502)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            self.wfile.write(json.dumps({"ok": False, "error": str(exc)}).encode("utf-8"))
            return

        if self.path == "/hooks/permission":
            result = {"decision": "allow", "reason": "approved_by_default"}
        else:
            result = {"ok": True}

        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.end_headers()
        self.wfile.write(json.dumps(result).encode("utf-8"))

    def log_message(self, format: str, *args: Any) -> None:
        return


def run_mock_loop(stop_event: threading.Event) -> None:
    stages = [
        {"event": "sessionstart", "status": "thinking", "message": "session started"},
        {"event": "pretooluse", "status": "waiting", "message": "permission needed"},
        {"event": "posttooluse", "status": "thinking", "message": "tool finished"},
        {"event": "notification", "status": "waiting", "message": "question from agent"},
        {"event": "done", "status": "done", "message": "task completed"},
    ]
    i = 0
    while not stop_event.is_set():
        stage = stages[i % len(stages)]
        evt = {
            "source": "codex-cli",
            "session_id": "mock-session-001",
            "requires_attention": stage["status"] == "waiting",
            **stage,
        }
        try:
            send_to_cpp_bridge(evt)
        except Exception:
            pass
        i += 1
        stop_event.wait(2.0)


def main() -> None:
    parser = argparse.ArgumentParser(description="Island 2.0 Python adapter hub")
    parser.add_argument("--mock", action="store_true", help="Emit mock events for UI testing")
    parser.add_argument("--port", type=int, default=HOOK_SERVER_PORT, help="HTTP hook listen port")
    parser.add_argument("--no-codex-watch", action="store_true", help="Disable Codex session watcher")
    parser.add_argument(
        "--vscode-log-watch",
        action="store_true",
        help="Enable VSCode Codex log watcher (disabled by default for stable per-directory session grouping)",
    )
    parser.add_argument(
        "--codex-sessions-dir",
        type=str,
        default=str(Path.home() / ".codex" / "sessions"),
        help="Codex sessions directory to watch",
    )
    args = parser.parse_args()

    server = ThreadingHTTPServer(("127.0.0.1", args.port), HookHandler)
    print(f"[adapter_hub] listening on http://127.0.0.1:{args.port}")
    print(f"[adapter_hub] forwarding to tcp://{CPP_BRIDGE_HOST}:{CPP_BRIDGE_PORT}")

    stop_event = threading.Event()
    mock_thread = None
    codex_watcher = None
    vscode_log_watcher = None
    enable_vscode_log_watch = args.vscode_log_watch
    if args.mock:
        mock_thread = threading.Thread(target=run_mock_loop, args=(stop_event,), daemon=True)
        mock_thread.start()
        print("[adapter_hub] mock event generator enabled")

    if not args.no_codex_watch:
        codex_dir = Path(os.path.expandvars(os.path.expanduser(args.codex_sessions_dir)))
        codex_watcher = CodexSessionWatcher(
            codex_dir,
            stop_event,
            forward_vscode_events=True,
        )
        codex_watcher.start()
        print(f"[adapter_hub] codex watcher enabled: {codex_dir}")

    if enable_vscode_log_watch:
        roots: list[Path] = []
        appdata = os.environ.get("APPDATA")
        if appdata:
            roots.append(Path(appdata) / "Code" / "logs")
            roots.append(Path(appdata) / "Code - Insiders" / "logs")
        roots.append(Path.home() / "AppData" / "Roaming" / "Code" / "logs")
        roots.append(Path.home() / "AppData" / "Roaming" / "Code - Insiders" / "logs")

        dedup: list[Path] = []
        seen_roots: set[str] = set()
        for r in roots:
            k = str(r).lower()
            if k in seen_roots:
                continue
            seen_roots.add(k)
            dedup.append(r)

        vscode_log_watcher = VscodeCodexLogWatcher(dedup, stop_event)
        vscode_log_watcher.start()
        enabled = [str(r) for r in dedup if r.exists()]
        print(f"[adapter_hub] vscode watcher enabled: {enabled if enabled else [str(r) for r in dedup]}")

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        stop_event.set()
        server.shutdown()
        server.server_close()
        if mock_thread:
            mock_thread.join(timeout=1.0)
        if codex_watcher:
            codex_watcher.join(timeout=1.0)
        if vscode_log_watcher:
            vscode_log_watcher.join(timeout=1.0)


if __name__ == "__main__":
    main()
