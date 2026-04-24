#include "IslandWindow.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <shellapi.h>
#include <windowsx.h>

namespace {
COLORREF kBgTop = RGB(249, 249, 249);          // surface
COLORREF kBgBottom = RGB(243, 243, 243);       // surface-container-low
COLORREF kGhostBorder = RGB(236, 238, 244);    // very soft outline fallback
COLORREF kGlass = RGB(255, 255, 255);          // surface-container-lowest
COLORREF kSurfaceCard = RGB(255, 255, 255);    // level-2 cards
COLORREF kSurfaceMuted = RGB(243, 243, 243);   // level-1 sections
COLORREF kSurfaceHigh = RGB(232, 232, 232);    // level-3 interactive
COLORREF kTextPrimary = RGB(26, 28, 28);
COLORREF kTextSecondary = RGB(65, 71, 83);
COLORREF kTextMuted = RGB(111, 118, 131);
COLORREF kThinking = RGB(0, 82, 174);
COLORREF kPrimaryContainer = RGB(0, 106, 220);
COLORREF kAttention = RGB(147, 57, 0);
COLORREF kDone = RGB(72, 94, 138);
COLORREF kError = RGB(186, 26, 26);

COLORREF kThinkingChipBg = RGB(215, 226, 255);
COLORREF kAttentionChipBg = RGB(255, 219, 204);
COLORREF kDoneChipBg = RGB(215, 226, 255);
COLORREF kErrorChipBg = RGB(255, 218, 214);

COLORREF kToastBg = RGB(242, 247, 255);
COLORREF kToastBorder = RGB(221, 232, 250);
COLORREF kThinkingCardBg = RGB(244, 248, 255);
COLORREF kThinkingCardBorder = RGB(244, 248, 255);
COLORREF kThinkingAccent = RGB(0, 106, 220);

uint64_t nowMs() {
  return static_cast<uint64_t>(GetTickCount64());
}

HFONT makeUiFont(int px, int weight) {
  return CreateFontW(
    px, 0, 0, 0, weight, FALSE, FALSE, FALSE,
    DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
    VARIABLE_PITCH, L"Segoe UI Variable Text");
}

HFONT makeDisplayFont(int px, int weight) {
  return CreateFontW(
    px, 0, 0, 0, weight, FALSE, FALSE, FALSE,
    DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
    VARIABLE_PITCH, L"Segoe UI Variable Display");
}

HFONT makeMonoFont(int px, int weight) {
  return CreateFontW(
    px, 0, 0, 0, weight, FALSE, FALSE, FALSE,
    DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
    FIXED_PITCH, L"Cascadia Mono");
}

void drawRoundedRect(HDC hdc, const RECT& r, int radius, COLORREF fill, COLORREF border) {
  HBRUSH fillBrush = CreateSolidBrush(fill);
  HPEN pen = CreatePen(PS_SOLID, 1, border);
  HGDIOBJ oldBrush = SelectObject(hdc, fillBrush);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
  SelectObject(hdc, oldBrush);
  SelectObject(hdc, oldPen);
  DeleteObject(fillBrush);
  DeleteObject(pen);
}

void drawRobotGlyph(HDC hdc, RECT rc, COLORREF color) {
  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HBRUSH brush = CreateSolidBrush(color);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  HBRUSH oldBrush = static_cast<HBRUSH>(SelectObject(hdc, brush));

  int w = rc.right - rc.left;
  int h = rc.bottom - rc.top;
  int cx = rc.left + w / 2;
  int top = rc.top + 3;
  int headW = std::max(10, w - 8);
  int headH = std::max(8, h - 10);
  RECT head{
    cx - headW / 2,
    top + 2,
    cx + headW / 2,
    top + 2 + headH
  };
  RoundRect(hdc, head.left, head.top, head.right, head.bottom, 4, 4);
  Ellipse(hdc, cx - 5, head.top + 3, cx - 1, head.top + 7);
  Ellipse(hdc, cx + 1, head.top + 3, cx + 5, head.top + 7);
  Rectangle(hdc, cx - 4, head.bottom - 5, cx + 4, head.bottom - 3);
  MoveToEx(hdc, cx, head.top - 3, nullptr);
  LineTo(hdc, cx, head.top);
  Ellipse(hdc, cx - 1, head.top - 5, cx + 1, head.top - 3);

  SelectObject(hdc, oldPen);
  SelectObject(hdc, oldBrush);
  DeleteObject(brush);
  DeleteObject(pen);
}

bool hasRobotSvgAsset() {
  static bool checked = false;
  static bool ok = false;
  if (checked) return ok;
  checked = true;

  wchar_t modulePath[MAX_PATH] = {};
  if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
    return false;
  }
  namespace fs = std::filesystem;
  fs::path exeDir = fs::path(modulePath).parent_path();
  fs::path root = fs::weakly_canonical(exeDir / L".." / L".." / L"..");
  fs::path svg = root / L"svg" / L"机器人.svg";
  if (!fs::exists(svg)) return false;

  std::ifstream in(svg, std::ios::binary);
  if (!in) return false;
  std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  ok = content.find("viewBox=\"0 0 1024 1024\"") != std::string::npos &&
       content.find("M928 384h96v384h-96z") != std::string::npos;
  return ok;
}

bool hasBrowserSvgAsset() {
  static bool checked = false;
  static bool ok = false;
  if (checked) return ok;
  checked = true;

  wchar_t modulePath[MAX_PATH] = {};
  if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
    return false;
  }
  namespace fs = std::filesystem;
  fs::path exeDir = fs::path(modulePath).parent_path();
  fs::path root = fs::weakly_canonical(exeDir / L".." / L".." / L"..");
  fs::path svg = root / L"svg" / L"浏览器.svg";
  if (!fs::exists(svg)) return false;

  std::ifstream in(svg, std::ios::binary);
  if (!in) return false;
  std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  ok = content.find("viewBox=\"0 0 1024 1024\"") != std::string::npos &&
       content.find("M765.5 70.3C685.2 23.9") != std::string::npos;
  return ok;
}

bool hasSettingsSvgAsset() {
  static bool checked = false;
  static bool ok = false;
  if (checked) return ok;
  checked = true;

  wchar_t modulePath[MAX_PATH] = {};
  if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
    return false;
  }
  namespace fs = std::filesystem;
  fs::path exeDir = fs::path(modulePath).parent_path();
  fs::path root = fs::weakly_canonical(exeDir / L".." / L".." / L"..");
  fs::path svg = root / L"svg" / L"设置.svg";
  ok = fs::exists(svg);
  return ok;
}

void drawBrowserFallbackGlyph(HDC hdc, RECT rc, COLORREF color) {
  HPEN pen = CreatePen(PS_SOLID, 2, color);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));

  int w = rc.right - rc.left;
  int h = rc.bottom - rc.top;
  int cx = rc.left + w / 2;
  int cy = rc.top + h / 2;
  int r = std::max(4, std::min(w, h) / 2 - 2);

  Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
  Arc(hdc, cx - r, cy - r / 2, cx + r, cy + r / 2, cx - r, cy, cx + r, cy);
  Arc(hdc, cx - r / 2, cy - r, cx + r / 2, cy + r, cx, cy - r, cx, cy + r);
  MoveToEx(hdc, cx - r, cy, nullptr);
  LineTo(hdc, cx + r, cy);

  SelectObject(hdc, oldBrush);
  SelectObject(hdc, oldPen);
  DeleteObject(pen);
}

void drawBrowserFromSvgAsset(HDC hdc, RECT rc, COLORREF color) {
  if (!hasBrowserSvgAsset()) {
    drawBrowserFallbackGlyph(hdc, rc, color);
    return;
  }
  // Render a clean browser/globe mark while ensuring the icon asset exists.
  drawBrowserFallbackGlyph(hdc, rc, color);
}

void drawRobotFromSvgAsset(HDC hdc, RECT rc, COLORREF color) {
  if (!hasRobotSvgAsset()) {
    drawRobotGlyph(hdc, rc, color);
    return;
  }

  HPEN pen = CreatePen(PS_SOLID, 1, color);
  HBRUSH brush = CreateSolidBrush(color);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, pen));
  HBRUSH oldBrush = static_cast<HBRUSH>(SelectObject(hdc, brush));

  const double sx = static_cast<double>(rc.right - rc.left) / 1024.0;
  const double sy = static_cast<double>(rc.bottom - rc.top) / 1024.0;
  auto X = [&](double x) { return rc.left + static_cast<int>(std::lround(x * sx)); };
  auto Y = [&](double y) { return rc.top + static_cast<int>(std::lround(y * sy)); };

  Rectangle(hdc, X(0), Y(384), X(96), Y(768));
  Rectangle(hdc, X(928), Y(384), X(1024), Y(768));
  Rectangle(hdc, X(460.8), Y(64), X(563.2), Y(204.8));
  Rectangle(hdc, X(140.8), Y(204.8), X(883.2), Y(947.2));
  SelectObject(hdc, GetStockObject(NULL_BRUSH));
  Rectangle(hdc, X(243.2), Y(307.2), X(780.8), Y(844.8));
  SelectObject(hdc, brush);
  Ellipse(hdc, X(320), Y(448), X(448), Y(576));
  Ellipse(hdc, X(576), Y(448), X(704), Y(576));
  Rectangle(hdc, X(384), Y(652.8), X(640), Y(748.8));

  SelectObject(hdc, oldPen);
  SelectObject(hdc, oldBrush);
  DeleteObject(brush);
  DeleteObject(pen);
}

std::wstring prettySource(const std::string& source) {
  if (source == "codex-vscode") return L"Codex VSCode";
  if (source == "codex-cli") return L"Codex CLI";
  if (source == "chatgpt") return L"ChatGPT";
  if (source == "kimi") return L"Kimi";
  if (source == "doubao") return L"Doubao";
  if (source.empty()) return L"Unknown";
  std::wstring out(source.begin(), source.end());
  if (!out.empty()) {
    out[0] = static_cast<wchar_t>(std::towupper(out[0]));
  }
  return out;
}

std::wstring utf8ToWide(const std::string& input) {
  if (input.empty()) return L"";
  int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.c_str(), -1, nullptr, 0);
  if (needed <= 0) {
    // Fallback for non-UTF8 payloads.
    needed = MultiByteToWideChar(CP_ACP, 0, input.c_str(), -1, nullptr, 0);
    if (needed <= 0) return L"";
    std::wstring out(static_cast<size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_ACP, 0, input.c_str(), -1, out.data(), needed);
    return out;
  }
  std::wstring out(static_cast<size_t>(needed - 1), L'\0');
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.c_str(), -1, out.data(), needed);
  return out;
}

bool isDoneStatus(const std::string& status) {
  return status == "finish" || status == "done";
}

bool isAttentionStatus(const AgentState& state) {
  return state.status == "waiting" || state.status == "attention" || state.requiresAttention;
}

bool isActiveStatus(const AgentState& state) {
  if (isDoneStatus(state.status) || state.status == "idle") {
    return false;
  }
  return true;
}

std::wstring sourceType(const std::string& source) {
  if (source.rfind("codex-", 0) == 0) {
    return L"Agent";
  }
  return L"Web";
}

std::wstring statusLabel(const AgentState& agent) {
  if (agent.status == "thinking") return L"Working";
  if (isAttentionStatus(agent)) return L"Working";
  if (agent.status == "error") return L"Error";
  if (isDoneStatus(agent.status)) return L"Finish";
  if (agent.status == "idle") return L"Idle";
  return L"Working";
}

wchar_t statusIcon(const AgentState& agent) {
  if (agent.status == "thinking") return L'~';
  if (isAttentionStatus(agent)) return L'!';
  if (agent.status == "error") return L'x';
  if (isDoneStatus(agent.status)) return L'+';
  if (agent.status == "idle") return L'-';
  return L'*';
}

std::wstring collapsedHeadline(const AgentState& agent) {
  return prettySource(agent.source) + L" " + statusLabel(agent);
}

wchar_t sourceIconGlyph(const AgentState& agent) {
  if (agent.source == "codex-cli") return L'C';
  if (agent.source == "codex-vscode") return L'V';
  if (sourceType(agent.source) == L"Web") return L'W';
  return L'A';
}

void statusPalette(const AgentState& agent, COLORREF& text, COLORREF& chipBg, bool& pulsing) {
  pulsing = false;
  if (agent.status == "thinking") {
    text = kThinking;
    chipBg = kThinkingChipBg;
    pulsing = true;
    return;
  }
  if (isAttentionStatus(agent)) {
    text = kAttention;
    chipBg = kAttentionChipBg;
    pulsing = true;
    return;
  }
  if (agent.status == "error") {
    text = kError;
    chipBg = kErrorChipBg;
    pulsing = true;
    return;
  }
  if (isDoneStatus(agent.status)) {
    text = kDone;
    chipBg = kDoneChipBg;
    return;
  }
  text = kTextSecondary;
  chipBg = kSurfaceMuted;
}

std::wstring timeAgo(std::chrono::system_clock::time_point when) {
  auto now = std::chrono::system_clock::now();
  auto sec = std::chrono::duration_cast<std::chrono::seconds>(now - when).count();
  if (sec < 60) return L"just now";
  if (sec < 3600) return std::to_wstring(sec / 60) + L" min ago";
  if (sec < 86400) return std::to_wstring(sec / 3600) + L" h ago";
  return std::to_wstring(sec / 86400) + L" d ago";
}

std::wstring trimWide(const std::wstring& in) {
  size_t s = 0;
  while (s < in.size() && std::iswspace(in[s])) ++s;
  size_t e = in.size();
  while (e > s && std::iswspace(in[e - 1])) --e;
  return in.substr(s, e - s);
}

std::wstring toLowerWide(std::wstring in) {
  std::transform(in.begin(), in.end(), in.begin(), [](wchar_t ch) {
    return static_cast<wchar_t>(std::towlower(ch));
  });
  return in;
}

bool sourceIsCodex(const std::string& source) {
  return source == "codex-cli" || source == "codex-vscode" || source == "codex";
}

bool sourceIsChatgpt(const std::string& source) {
  return source == "chatgpt-web" || source == "chatgpt";
}

bool sourceIsClaude(const std::string& source) {
  return source == "claude-web" || source == "claude";
}

bool sourceIsKimi(const std::string& source) {
  return source == "kimi";
}

bool sourceIsDoubao(const std::string& source) {
  return source == "doubao";
}
}

IslandWindow::IslandWindow(HINSTANCE instance, SharedState& state)
  : hInstance_(instance), state_(state) {
  loadSettings();
}

IslandWindow::~IslandWindow() = default;

std::wstring IslandWindow::configPath() const {
  wchar_t modulePath[MAX_PATH] = {};
  if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
    return L"settings.ini";
  }
  namespace fs = std::filesystem;
  fs::path exeDir = fs::path(modulePath).parent_path();
  fs::path root = fs::weakly_canonical(exeDir / L".." / L".." / L"..");
  fs::path cfgDir = root / L"config";
  std::error_code ec;
  fs::create_directories(cfgDir, ec);
  return (cfgDir / L"settings.ini").wstring();
}

void IslandWindow::loadSettings() {
  settings_ = AppSettings{};
  std::wifstream in(configPath());
  if (!in) return;
  std::wstring line;
  while (std::getline(in, line)) {
    line = trimWide(line);
    if (line.empty() || line[0] == L'#') continue;
    size_t eq = line.find(L'=');
    if (eq == std::wstring::npos) continue;
    std::wstring key = toLowerWide(trimWide(line.substr(0, eq)));
    std::wstring val = toLowerWide(trimWide(line.substr(eq + 1)));
    bool on = (val == L"1" || val == L"true" || val == L"on" || val == L"yes");
    if (key == L"global_enabled") settings_.globalEnabled = on;
    else if (key == L"agent_monitoring_enabled") settings_.agentMonitoringEnabled = on;
    else if (key == L"agent_codex_enabled") settings_.agentCodexEnabled = on;
    else if (key == L"web_monitoring_enabled") settings_.webMonitoringEnabled = on;
    else if (key == L"web_chatgpt_enabled") settings_.webChatgptEnabled = on;
    else if (key == L"agent_claude_enabled") settings_.agentClaudeEnabled = on;
    else if (key == L"web_kimi_enabled") settings_.webKimiEnabled = on;
    else if (key == L"web_doubao_enabled") settings_.webDoubaoEnabled = on;
  }
}

void IslandWindow::saveSettings() const {
  std::wofstream out(configPath(), std::ios::trunc);
  if (!out) return;
  auto onoff = [](bool v) { return v ? L"1" : L"0"; };
  out << L"global_enabled=" << onoff(settings_.globalEnabled) << L"\n";
  out << L"agent_monitoring_enabled=" << onoff(settings_.agentMonitoringEnabled) << L"\n";
  out << L"agent_codex_enabled=" << onoff(settings_.agentCodexEnabled) << L"\n";
  out << L"web_monitoring_enabled=" << onoff(settings_.webMonitoringEnabled) << L"\n";
  out << L"web_chatgpt_enabled=" << onoff(settings_.webChatgptEnabled) << L"\n";
  out << L"agent_claude_enabled=" << onoff(settings_.agentClaudeEnabled) << L"\n";
  out << L"web_kimi_enabled=" << onoff(settings_.webKimiEnabled) << L"\n";
  out << L"web_doubao_enabled=" << onoff(settings_.webDoubaoEnabled) << L"\n";
}

void IslandWindow::resetSettingsToDefault() {
  settings_ = AppSettings{};
  saveSettings();
}

std::vector<AgentState> IslandWindow::filteredSnapshot() const {
  auto snapshot = state_.snapshot();
  std::vector<AgentState> out;
  out.reserve(snapshot.size());
  if (!settings_.globalEnabled) return out;

  for (const auto& st : snapshot) {
    if (sourceType(st.source) == L"Agent" && !settings_.agentMonitoringEnabled) continue;
    if (sourceType(st.source) == L"Web" && !settings_.webMonitoringEnabled) continue;
    if (sourceIsCodex(st.source) && !settings_.agentCodexEnabled) continue;
    if (sourceIsChatgpt(st.source) && !settings_.webChatgptEnabled) continue;
    if (sourceIsClaude(st.source) && !settings_.agentClaudeEnabled) continue;
    if (sourceIsKimi(st.source) && !settings_.webKimiEnabled) continue;
    if (sourceIsDoubao(st.source) && !settings_.webDoubaoEnabled) continue;
    out.push_back(st);
  }
  return out;
}

bool IslandWindow::create() {
  const wchar_t* className = L"Island2WindowClass";

  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = IslandWindow::WndProc;
  wc.hInstance = hInstance_;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.hbrBackground = CreateSolidBrush(kBgBottom);
  wc.lpszClassName = className;

  if (!RegisterClassExW(&wc)) {
    return false;
  }

  int x = (GetSystemMetrics(SM_CXSCREEN) - collapsedWidth_) / 2;
  int y = 12;

  hWnd_ = CreateWindowExW(
    WS_EX_TOPMOST | WS_EX_APPWINDOW,
    className,
    L"Island 2.0",
    WS_POPUP | WS_VISIBLE,
    x,
    y,
    collapsedWidth_,
    collapsedHeight_,
    nullptr,
    nullptr,
    hInstance_,
    this
  );

  if (!hWnd_) {
    return false;
  }

  currentWidth_ = collapsedWidth_;
  currentHeight_ = collapsedHeight_;
  currentRadius_ = collapsedRadius_;
  updateWindowGeometry();

  ShowWindow(hWnd_, SW_SHOW);
  UpdateWindow(hWnd_);
  return true;
}

int IslandWindow::run() {
  MSG msg{};
  while (GetMessage(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  return static_cast<int>(msg.wParam);
}

void IslandWindow::notifyDataUpdated() {
  if (hWnd_) {
    PostMessage(hWnd_, WM_APP_STATE_UPDATED, 0, 0);
  }
}

LRESULT CALLBACK IslandWindow::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
  IslandWindow* self = nullptr;
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
    self = reinterpret_cast<IslandWindow*>(cs->lpCreateParams);
    SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    self->hWnd_ = hWnd;
  } else {
    self = reinterpret_cast<IslandWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
  }

  if (self) {
    return self->handleMessage(msg, wParam, lParam);
  }
  return DefWindowProcW(hWnd, msg, wParam, lParam);
}

LRESULT IslandWindow::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
  switch (msg) {
    case WM_APP_STATE_UPDATED:
      refreshDerivedState();
      if (expanded_ && !animating_) {
        expandedHeight_ = computeExpandedHeight();
        currentHeight_ = expandedHeight_;
        updateWindowGeometry();
      }
      InvalidateRect(hWnd_, nullptr, TRUE);
      return 0;
    case WM_TIMER:
      if (wParam == kAnimTimerId) {
        onAnimationTick();
        return 0;
      }
      break;
    case WM_ERASEBKGND:
      return 1;
    case WM_LBUTTONDOWN: {
      POINT p{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
      pointerDown_ = true;
      pointerMoved_ = false;
      pressPoint_ = p;
      pressStartMs_ = nowMs();
      pressWhileCollapsed_ = (!expanded_ && !animating_);
      pressOnClose_ = (!pressWhileCollapsed_) && pointInRect(p, toggleButtonRect());
      pressOnSettings_ = (!pressWhileCollapsed_) && pointInRect(p, settingsButtonRect());
      pressOnHeader_ = pressWhileCollapsed_ ? true : (p.y <= headerHeight_ && !pressOnClose_ && !pressOnSettings_);
      return 0;
    }
    case WM_MOUSEMOVE: {
      if (settingsView_) {
        POINT p{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        int hit = hitTestSettingsAction(p);
        if (hit != hoverAction_) {
          hoverAction_ = hit;
          InvalidateRect(hWnd_, nullptr, FALSE);
        }
      }
      if (!pointerDown_ || !pressOnHeader_) {
        break;
      }
      POINT p{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
      int dx = std::abs(p.x - pressPoint_.x);
      int dy = std::abs(p.y - pressPoint_.y);
      if (!pointerMoved_ && (dx > dragThresholdPx_ || dy > dragThresholdPx_)) {
        pointerMoved_ = true;
        pointerDown_ = false;
        beginDrag();
      }
      return 0;
    }
    case WM_LBUTTONUP: {
      if (!pointerDown_) {
        break;
      }
      pointerDown_ = false;

      if (pressOnHeader_ && !pointerMoved_) {
        if (pressWhileCollapsed_) {
          startToggleAnimation(true);
        } else if (expanded_ || animating_) {
          startToggleAnimation(false);
        }
      }
      if (!pressWhileCollapsed_ && !pointerMoved_ && !pressOnClose_ && !pressOnHeader_) {
        if (handleSettingsClick(pressPoint_)) {
          InvalidateRect(hWnd_, nullptr, TRUE);
        }
      }
      if (pressOnSettings_ && !pointerMoved_) {
        settingsView_ = !settingsView_;
        hoverAction_ = 0;
        if (settingsView_) {
          settingsPage_ = SettingsPage::Root;
          activeConfigTarget_ = ConfigureTarget::None;
          configPanelHint_ = L"Select Agent Monitoring or Web Monitoring to continue.";
        }
        if (expanded_ && !animating_) {
          expandedHeight_ = computeExpandedHeight();
          currentHeight_ = expandedHeight_;
          updateWindowGeometry();
        }
        InvalidateRect(hWnd_, nullptr, TRUE);
      }
      if (pressOnClose_ && !pointerMoved_) {
        DestroyWindow(hWnd_);
      }
      pressOnHeader_ = false;
      pressWhileCollapsed_ = false;
      pressOnClose_ = false;
      pressOnSettings_ = false;
      pointerMoved_ = false;
      return 0;
    }
    case WM_MOUSELEAVE:
      if (hoverAction_ != 0) {
        hoverAction_ = 0;
        InvalidateRect(hWnd_, nullptr, FALSE);
      }
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT ps{};
      HDC hdc = BeginPaint(hWnd_, &ps);
      paint(hdc);
      EndPaint(hWnd_, &ps);
      return 0;
    }
    case WM_DESTROY:
      KillTimer(hWnd_, kAnimTimerId);
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hWnd_, msg, wParam, lParam);
}

void IslandWindow::applyWindowShape() {
  RECT rc{};
  GetClientRect(hWnd_, &rc);
  int r = std::max(8, currentRadius_);
  HRGN region = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, r * 2, r * 2);
  SetWindowRgn(hWnd_, region, TRUE);
}

void IslandWindow::updateWindowGeometry() {
  RECT rc{};
  GetWindowRect(hWnd_, &rc);
  SetWindowPos(hWnd_, HWND_TOPMOST, rc.left, rc.top, currentWidth_, currentHeight_, SWP_NOACTIVATE);
  applyWindowShape();
}

void IslandWindow::startToggleAnimation(bool expand) {
  if (targetExpanded_ == expand && animating_) return;
  if (expand) {
    expandedHeight_ = computeExpandedHeight();
  }
  targetExpanded_ = expand;
  animating_ = true;
  animStartMs_ = nowMs();
  SetTimer(hWnd_, kAnimTimerId, 16, nullptr);
}

void IslandWindow::onAnimationTick() {
  const uint64_t elapsed = nowMs() - animStartMs_;
  double t = static_cast<double>(elapsed) / static_cast<double>(animDurationMs_);
  if (t >= 1.0) {
    t = 1.0;
  }
  const double s = easeSpring(t);

  const int fromW = targetExpanded_ ? collapsedWidth_ : expandedWidth_;
  const int toW = targetExpanded_ ? expandedWidth_ : collapsedWidth_;
  const int fromH = targetExpanded_ ? collapsedHeight_ : expandedHeight_;
  const int toH = targetExpanded_ ? expandedHeight_ : collapsedHeight_;
  const int fromR = targetExpanded_ ? collapsedRadius_ : expandedRadius_;
  const int toR = targetExpanded_ ? expandedRadius_ : collapsedRadius_;

  currentWidth_ = static_cast<int>(fromW + (toW - fromW) * s);
  currentHeight_ = static_cast<int>(fromH + (toH - fromH) * s);
  currentRadius_ = static_cast<int>(fromR + (toR - fromR) * s);

  updateWindowGeometry();
  InvalidateRect(hWnd_, nullptr, TRUE);

  if (t >= 1.0) {
    animating_ = false;
    expanded_ = targetExpanded_;
    if (expanded_) {
      expandedHeight_ = computeExpandedHeight();
      currentHeight_ = expandedHeight_;
      updateWindowGeometry();
    }
    KillTimer(hWnd_, kAnimTimerId);
  }
}

double IslandWindow::easeSpring(double t) const {
  t = std::clamp(t, 0.0, 1.0);
  // Smooth cubic with very subtle spring tail.
  double cubic = 1.0 - std::pow(1.0 - t, 3.0);
  double tail = std::sin(t * 3.1415926) * 0.025 * (1.0 - t);
  return std::clamp(cubic + tail, 0.0, 1.02);
}

int IslandWindow::computeExpandedHeight() const {
  if (settingsView_) {
    return std::clamp(headerHeight_ + 700, minExpandedHeight_, maxExpandedHeight_);
  }
  auto snapshot = filteredSnapshot();
  if (snapshot.empty()) {
    return std::clamp(headerHeight_ + 210, minExpandedHeight_, maxExpandedHeight_);
  }

  int agentCount = 0;
  int webCount = 0;
  for (const auto& st : snapshot) {
    if (sourceType(st.source) == L"Agent") agentCount++;
    else webCount++;
  }

  int total = headerHeight_ + 20;
  const int sectionHeader = 42;
  const int sectionBottom = 12;
  const int sectionGap = 10;
  const int rowHeight = 96;
  const int rowGap = 8;

  if (agentCount > 0) {
    total += sectionHeader + sectionBottom + agentCount * rowHeight + std::max(0, agentCount - 1) * rowGap;
    total += sectionGap;
  }
  if (webCount > 0) {
    total += sectionHeader + sectionBottom + webCount * rowHeight + std::max(0, webCount - 1) * rowGap;
    total += sectionGap;
  }
  total += 10;
  return std::clamp(total, minExpandedHeight_, maxExpandedHeight_);
}

void IslandWindow::refreshDerivedState() {
  auto snapshot = filteredSnapshot();
  for (const auto& st : snapshot) {
    auto it = lastStatusByKey_.find(st.key);
    const bool nowDone = isDoneStatus(st.status);
    const bool wasDone = (it != lastStatusByKey_.end()) && isDoneStatus(it->second);
    // VSCode stream events are noisy and can transiently emit finish;
    // suppress completion toast for VSCode to avoid false popup spam.
    if (nowDone && !wasDone && st.source != "codex-vscode") {
      completionToastUntilMs_ = nowMs() + 4000;
      std::wstring source = prettySource(st.source);
      completionToastText_ = source + L" finish";
    }
    lastStatusByKey_[st.key] = st.status;
  }
}

void IslandWindow::drawCapsuleBackground(HDC hdc, RECT client, int radius) {
  const int width = client.right - client.left;
  const int height = client.bottom - client.top;

  TRIVERTEX v[2]{};
  v[0].x = 0;
  v[0].y = 0;
  v[0].Red = static_cast<COLOR16>(GetRValue(kBgTop) << 8);
  v[0].Green = static_cast<COLOR16>(GetGValue(kBgTop) << 8);
  v[0].Blue = static_cast<COLOR16>(GetBValue(kBgTop) << 8);
  v[0].Alpha = 0x0000;

  v[1].x = width;
  v[1].y = height;
  v[1].Red = static_cast<COLOR16>(GetRValue(kBgBottom) << 8);
  v[1].Green = static_cast<COLOR16>(GetGValue(kBgBottom) << 8);
  v[1].Blue = static_cast<COLOR16>(GetBValue(kBgBottom) << 8);
  v[1].Alpha = 0x0000;

  GRADIENT_RECT gRect{0, 1};
  ::GradientFill(hdc, v, 2, &gRect, 1, GRADIENT_FILL_RECT_V);

  HPEN border = CreatePen(PS_SOLID, 1, kBgBottom);
  HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, border));
  HBRUSH fillBrush = CreateSolidBrush(kGlass);
  HGDIOBJ oldBrush = SelectObject(hdc, fillBrush);
  RoundRect(hdc, 0, 0, width, height, radius * 2, radius * 2);
  SelectObject(hdc, oldBrush);
  SelectObject(hdc, oldPen);
  DeleteObject(fillBrush);
  DeleteObject(border);
}

void IslandWindow::drawStatusDot(HDC hdc, int cx, int cy, COLORREF color, int baseRadius, bool pulsing) {
  int r = baseRadius;
  if (pulsing) {
    double phase = std::sin(nowMs() / 220.0);
    r += static_cast<int>(std::round((phase + 1.0) * 0.8));
  }
  HBRUSH brush = CreateSolidBrush(color);
  HBRUSH old = static_cast<HBRUSH>(SelectObject(hdc, brush));
  Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
  SelectObject(hdc, old);
  DeleteObject(brush);
}

void IslandWindow::drawRoundedPill(
  HDC hdc,
  RECT rc,
  COLORREF fill,
  COLORREF border,
  COLORREF text,
  const std::wstring& label,
  HFONT font) {
  drawRoundedRect(hdc, rc, (rc.bottom - rc.top) / 2, fill, border);
  HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font));
  SetTextColor(hdc, text);
  DrawTextW(hdc, label.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  SelectObject(hdc, oldFont);
}

void IslandWindow::paint(HDC hdc) {
  RECT client{};
  GetClientRect(hWnd_, &client);

  HDC memDc = CreateCompatibleDC(hdc);
  HBITMAP bmp = CreateCompatibleBitmap(hdc, client.right, client.bottom);
  HGDIOBJ oldBmp = SelectObject(memDc, bmp);

  RECT fill = client;
  HBRUSH base = CreateSolidBrush(kBgBottom);
  FillRect(memDc, &fill, base);
  DeleteObject(base);

  SetBkMode(memDc, TRANSPARENT);
  drawCapsuleBackground(memDc, client, currentRadius_);

  // Content switches around midway of the animation.
  bool showExpanded = expanded_ || (animating_ && targetExpanded_) || currentHeight_ > (collapsedHeight_ + 30);
  if (showExpanded) {
    drawHeader(memDc, client);
    if (settingsView_) drawSettingsBody(memDc, client);
    else drawExpandedBody(memDc, client);
  } else {
    drawCollapsedBody(memDc, client);
  }

  BitBlt(hdc, 0, 0, client.right, client.bottom, memDc, 0, 0, SRCCOPY);

  SelectObject(memDc, oldBmp);
  DeleteObject(bmp);
  DeleteDC(memDc);
}

void IslandWindow::drawHeader(HDC hdc, RECT client) {
  (void)client;
  HFONT titleFont = makeUiFont(21, 650);
  HFONT iconFont = makeUiFont(16, FW_BOLD);
  HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, titleFont));

  SetTextColor(hdc, kTextPrimary);
  TextOutW(hdc, 18, 10, L"Vibe Island", 11);

  RECT settingsBtn = settingsButtonRect();
  drawRoundedRect(hdc, settingsBtn, 10, settingsView_ ? kThinkingChipBg : kSurfaceHigh, settingsView_ ? kThinkingChipBg : kSurfaceHigh);
  SelectObject(hdc, iconFont);
  SetTextColor(hdc, settingsView_ ? kThinking : kTextSecondary);
  DrawTextW(hdc, hasSettingsSvgAsset() ? L"\x2699" : L"s", -1, &settingsBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  RECT btn = toggleButtonRect();
  drawRoundedRect(hdc, btn, 10, kSurfaceHigh, kSurfaceHigh);
  SelectObject(hdc, iconFont);
  SetTextColor(hdc, kTextSecondary);
  DrawTextW(hdc, L"x", -1, &btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  SelectObject(hdc, oldFont);
  DeleteObject(titleFont);
  DeleteObject(iconFont);
}

void IslandWindow::drawCollapsedBody(HDC hdc, RECT client) {
  auto snapshot = filteredSnapshot();
  int workingCount = 0;
  int finishCount = 0;
  int idleCount = 0;
  const AgentState* latest = nullptr;
  for (const auto& st : snapshot) {
    if (!latest || st.updatedAt > latest->updatedAt) {
      latest = &st;
    }
    if (isActiveStatus(st)) {
      workingCount++;
    }
    if (isDoneStatus(st.status)) {
      finishCount++;
    }
    if (st.status == "idle") {
      idleCount++;
    }
  }

  AgentState visual{};
  if (latest) visual = *latest;
  else visual.status = "idle";
  COLORREF iconColor = kTextSecondary;
  COLORREF iconBg = kThinkingChipBg;
  bool pulsing = false;
  statusPalette(visual, iconColor, iconBg, pulsing);

  RECT islandCard{ 10, 10, client.right - 10, client.bottom - 10 };
  drawRoundedRect(hdc, islandCard, 30, RGB(241, 244, 250), RGB(241, 244, 250));

  RECT iconWrap{ islandCard.left + 14, islandCard.top + 10, islandCard.left + 84, islandCard.top + 80 };
  drawRoundedRect(hdc, iconWrap, 26, iconBg, iconBg);
  drawStatusDot(hdc, (iconWrap.left + iconWrap.right) / 2, (iconWrap.top + iconWrap.bottom) / 2, iconColor, 10, pulsing);

  HFONT headlineFont = makeUiFont(22, 650);
  HFONT subFont = makeUiFont(14, FW_MEDIUM);

  HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, headlineFont));
  SetTextColor(hdc, kTextPrimary);
  std::wstring headline = latest ? collapsedHeadline(*latest) : L"No active tasks";
  TextOutW(hdc, islandCard.left + 102, islandCard.top + 13, headline.c_str(), static_cast<int>(headline.size()));

  SelectObject(hdc, subFont);
  SetTextColor(hdc, RGB(92, 103, 121));
  std::wstring subLine;
  if (latest) {
    subLine =
      L"\x2022 " + std::to_wstring(workingCount) + L" working  |  " +
      std::to_wstring(finishCount) + L" finish  |  " +
      std::to_wstring(idleCount) + L" idle";
  } else {
    subLine = L"\x2022 Working 0  |  Finish 0  |  Idle 0";
  }
  TextOutW(hdc, islandCard.left + 102, islandCard.top + 53, subLine.c_str(), static_cast<int>(subLine.size()));

  if (completionToastUntilMs_ > nowMs() && !completionToastText_.empty()) {
    RECT toast{ islandCard.right - 168, islandCard.top + 16, islandCard.right - 16, islandCard.top + 50 };
    drawRoundedRect(hdc, toast, 12, kToastBg, kToastBorder);
    SetTextColor(hdc, kThinking);
    DrawTextW(hdc, completionToastText_.c_str(), -1, &toast, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  }

  SelectObject(hdc, oldFont);
  DeleteObject(headlineFont);
  DeleteObject(subFont);
}
void IslandWindow::drawExpandedBody(HDC hdc, RECT client) {
  auto snapshot = filteredSnapshot();
  const int outerX = 16;
  const int contentTop = headerHeight_ + 18;
  int y = contentTop;
  int listWidth = client.right - (outerX * 2);

  if (snapshot.empty()) {
    HFONT titleFont = makeDisplayFont(50, 650);
    HFONT bodyFont = makeUiFont(16, 450);

    HFONT old = static_cast<HFONT>(SelectObject(hdc, titleFont));
    SetTextColor(hdc, kTextPrimary);
    RECT centerTitle{ 0, y + 48, client.right, y + 102 };
    DrawTextW(hdc, L"No active tasks", -1, &centerTitle, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, bodyFont);
    SetTextColor(hdc, kTextMuted);
    RECT centerHint{ 0, y + 108, client.right, y + 146 };
    DrawTextW(hdc, L"Open Codex or web model tabs to populate.", -1, &centerHint, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, old);
    DeleteObject(titleFont);
    DeleteObject(bodyFont);
    return;
  }

  std::sort(snapshot.begin(), snapshot.end(), [](const AgentState& a, const AgentState& b) {
    const bool aHot = isActiveStatus(a);
    const bool bHot = isActiveStatus(b);
    if (aHot != bHot) return aHot > bHot;
    if (a.updatedAt != b.updatedAt) return a.updatedAt > b.updatedAt;
    if (a.source != b.source) return a.source < b.source;
    return a.sessionId < b.sessionId;
  });

  HFONT sourceFont = makeUiFont(22, FW_SEMIBOLD);
  HFONT metaFont = makeUiFont(14, FW_MEDIUM);
  HFONT bodyFont = makeUiFont(16, 450);
  HFONT footerFont = makeUiFont(15, 450);
  HFONT chipFont = makeUiFont(14, FW_SEMIBOLD);
  HFONT sectionFont = makeUiFont(22, FW_SEMIBOLD);

  int rowHeight = 104;
  int rowGap = 10;
  std::vector<const AgentState*> agentTasks;
  std::vector<const AgentState*> webTasks;
  for (const auto& st : snapshot) {
    if (sourceType(st.source) == L"Agent") agentTasks.push_back(&st);
    else webTasks.push_back(&st);
  }

  auto drawSection = [&](const std::wstring& title, const std::vector<const AgentState*>& tasks, COLORREF tagColor) {
    if (tasks.empty()) return;
    const int sectionHeader = 42;
    const int sectionPad = 10;
    const int sectionHeight = sectionHeader + sectionPad + static_cast<int>(tasks.size()) * rowHeight +
      std::max(0, static_cast<int>(tasks.size()) - 1) * rowGap + sectionPad;

    RECT section{ outerX, y, outerX + listWidth, y + sectionHeight };
    drawRoundedRect(hdc, section, 16, kSurfaceMuted, kSurfaceMuted);
    bool sectionActive = false;
    for (const auto* t : tasks) {
      if (t && isActiveStatus(*t)) {
        sectionActive = true;
        break;
      }
    }
    COLORREF dotColor = sectionActive ? kThinking : RGB(205, 214, 228);
    drawStatusDot(hdc, section.left + 20, section.top + 20, dotColor, 5, sectionActive);
    HFONT old = static_cast<HFONT>(SelectObject(hdc, sectionFont));
    SetTextColor(hdc, kTextPrimary);
    TextOutW(hdc, section.left + 34, section.top + 12, title.c_str(), static_cast<int>(title.size()));
    SelectObject(hdc, old);

    int cardY = section.top + sectionHeader;
    for (size_t i = 0; i < tasks.size(); ++i) {
      if (cardY + rowHeight > client.bottom - 10) break;
      const auto& agent = *tasks[i];
      RECT card{ section.left + 10, cardY, section.right - 10, cardY + rowHeight };

      COLORREF statusColor = kTextSecondary;
      COLORREF chipBg = kSurfaceMuted;
      bool pulsing = false;
      statusPalette(agent, statusColor, chipBg, pulsing);
      COLORREF cardFill = kSurfaceCard;
      COLORREF cardBorder = kSurfaceCard;
      if (agent.status == "thinking") {
        cardFill = kThinkingCardBg;
        cardBorder = kThinkingCardBorder;
      }
      drawRoundedRect(hdc, card, 14, cardFill, cardBorder);
      if (agent.status == "thinking") {
        RECT accent{ card.left + 3, card.top + 3, card.right - 3, card.top + 8 };
        HBRUSH accentBrush = CreateSolidBrush(kThinkingAccent);
        FillRect(hdc, &accent, accentBrush);
        DeleteObject(accentBrush);
      }

      drawStatusDot(hdc, card.left + 14, cardY + 16, statusColor, 3, pulsing);
      RECT sourceBadge{ card.left + 20, cardY + 12, card.left + 46, cardY + 38 };
      drawRoundedRect(hdc, sourceBadge, 12, chipBg, chipBg);
      if (sourceType(agent.source) == L"Agent") {
        drawRobotFromSvgAsset(hdc, sourceBadge, statusColor);
      } else {
        drawBrowserFromSvgAsset(hdc, sourceBadge, statusColor);
      }

      std::wstring source = prettySource(agent.source);
      std::wstring status = statusLabel(agent);
      std::wstring type = sourceType(agent.source);
      std::wstring path = utf8ToWide(agent.projectPath);
      std::wstring msg = utf8ToWide(agent.message);

      std::wstring primaryLine;
      if (type == L"Agent") {
        primaryLine = path.empty() ? L"No project path" : path;
      } else {
        primaryLine = msg.empty() ? L"No active topic" : msg;
      }
      if (primaryLine.size() > 66) primaryLine = primaryLine.substr(0, 66) + L"...";

      std::wstring secondaryLine;
      if (type == L"Agent") secondaryLine = msg.empty() ? L"Monitoring session" : msg;
      else secondaryLine = L"Open tab task";
      if (secondaryLine.size() > 70) secondaryLine = secondaryLine.substr(0, 70) + L"...";

      HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, sourceFont));
      SetTextColor(hdc, kTextPrimary);
      std::wstring titleLine = source + L" (" + type + L")";
      TextOutW(hdc, card.left + 56, cardY + 12, titleLine.c_str(), static_cast<int>(titleLine.size()));
      SelectObject(hdc, bodyFont);
      SetTextColor(hdc, kTextSecondary);
      TextOutW(hdc, card.left + 56, cardY + 41, primaryLine.c_str(), static_cast<int>(primaryLine.size()));
      SelectObject(hdc, footerFont);
      SetTextColor(hdc, kTextMuted);
      TextOutW(hdc, card.left + 56, cardY + 68, secondaryLine.c_str(), static_cast<int>(secondaryLine.size()));

      RECT statusChip{ card.right - 158, cardY + 14, card.right - 20, cardY + 40 };
      drawRoundedPill(hdc, statusChip, chipBg, chipBg, statusColor, status, chipFont);
      SelectObject(hdc, metaFont);
      SetTextColor(hdc, kTextMuted);
      std::wstring updateText = timeAgo(agent.updatedAt);
      TextOutW(hdc, card.right - 128, cardY + 70, updateText.c_str(), static_cast<int>(updateText.size()));
      drawStatusDot(hdc, card.right - 18, cardY + 64, kTextSecondary, 1, false);
      drawStatusDot(hdc, card.right - 18, cardY + 70, kTextSecondary, 1, false);
      drawStatusDot(hdc, card.right - 18, cardY + 76, kTextSecondary, 1, false);
      SelectObject(hdc, oldFont);
      cardY += rowHeight + rowGap;
    }
    y = section.bottom + 10;
  };

  drawSection(L"Agent Tasks", agentTasks, RGB(214, 226, 251));
  drawSection(L"Web Tasks", webTasks, RGB(231, 238, 248));

  DeleteObject(sourceFont);
  DeleteObject(metaFont);
  DeleteObject(bodyFont);
  DeleteObject(footerFont);
  DeleteObject(chipFont);
  DeleteObject(sectionFont);
}

void IslandWindow::drawToggle(HDC hdc, RECT rc, bool on) {
  COLORREF bg = on ? kThinking : RGB(220, 224, 233);
  COLORREF knob = RGB(255, 255, 255);
  drawRoundedRect(hdc, rc, (rc.bottom - rc.top) / 2, bg, bg);
  int h = rc.bottom - rc.top;
  int knobR = std::max(6, (h / 2) - 2);
  int cx = on ? (rc.right - knobR - 2) : (rc.left + knobR + 2);
  int cy = (rc.top + rc.bottom) / 2;
  HBRUSH b = CreateSolidBrush(knob);
  HBRUSH old = static_cast<HBRUSH>(SelectObject(hdc, b));
  Ellipse(hdc, cx - knobR, cy - knobR, cx + knobR, cy + knobR);
  SelectObject(hdc, old);
  DeleteObject(b);
}

RECT IslandWindow::settingsBackRect() const {
  return RECT{ 20, headerHeight_ + 14, 58, headerHeight_ + 46 };
}

RECT IslandWindow::settingRowRect(int rowIndex) const {
  const int rowHeight = 96;
  const int gap = 12;
  const int top = headerHeight_ + 84 + rowIndex * (rowHeight + gap);
  return RECT{ 34, top, expandedWidth_ - 24, top + rowHeight };
}

RECT IslandWindow::settingToggleRect(int rowIndex) const {
  RECT row = settingRowRect(rowIndex);
  return RECT{ row.right - 88, row.top + 31, row.right - 24, row.top + 65 };
}

RECT IslandWindow::settingConfigRect(int rowIndex) const {
  RECT row = settingRowRect(rowIndex);
  return RECT{ row.right - 236, row.top + 26, row.right - 98, row.top + 70 };
}

RECT IslandWindow::configChildRowRect(int rowIndex) const {
  const int rowHeight = 90;
  const int gap = 12;
  const int top = headerHeight_ + 94 + rowIndex * (rowHeight + gap);
  return RECT{ 52, top, expandedWidth_ - 34, top + rowHeight };
}

RECT IslandWindow::configChildToggleRect(int rowIndex) const {
  RECT row = configChildRowRect(rowIndex);
  return RECT{ row.right - 84, row.top + 28, row.right - 24, row.top + 60 };
}

RECT IslandWindow::configChildConfigureRect(int rowIndex) const {
  RECT row = configChildRowRect(rowIndex);
  return RECT{ row.right - 228, row.top + 24, row.right - 96, row.top + 64 };
}

RECT IslandWindow::openLogsRect() const {
  return RECT{ 34, headerHeight_ + 654, 200, headerHeight_ + 694 };
}

RECT IslandWindow::resetRect() const {
  return RECT{ 216, headerHeight_ + 654, 392, headerHeight_ + 694 };
}

RECT IslandWindow::testConnectionRect() const {
  return RECT{ expandedWidth_ - 200, headerHeight_ + 654, expandedWidth_ - 34, headerHeight_ + 694 };
}

RECT IslandWindow::configPrimaryRect() const {
  return RECT{ 52, headerHeight_ + 612, 230, headerHeight_ + 648 };
}

RECT IslandWindow::configSecondaryRect() const {
  return RECT{ 242, headerHeight_ + 612, 420, headerHeight_ + 648 };
}

int IslandWindow::hitTestSettingsAction(POINT p) const {
  if (!settingsView_) return 0;
  if (pointInRect(p, settingsBackRect())) return 1;

  if (settingsPage_ == SettingsPage::Root) {
    for (int i = 0; i < 2; ++i) {
      if (pointInRect(p, settingConfigRect(i))) return 10 + i;
      if (pointInRect(p, settingToggleRect(i))) return 20 + i;
      if (pointInRect(p, settingRowRect(i))) return 2 + i;
    }
    return 0;
  }

  if (settingsPage_ == SettingsPage::Agent || settingsPage_ == SettingsPage::Web) {
    const int childCount = (settingsPage_ == SettingsPage::Agent) ? 2 : 3;
    for (int i = 0; i < childCount; ++i) {
      if (pointInRect(p, configChildConfigureRect(i))) return 60 + i;
      if (pointInRect(p, configChildToggleRect(i))) return 50 + i;
    }
    return 0;
  }

  if (settingsPage_ == SettingsPage::Detail) {
    if (pointInRect(p, openLogsRect())) return 31;
    if (pointInRect(p, resetRect())) return 32;
    if (pointInRect(p, testConnectionRect())) return 33;
    if (pointInRect(p, configPrimaryRect())) return 40;
    if (pointInRect(p, configSecondaryRect())) return 41;
  }

  return 0;
}

bool IslandWindow::handleSettingsClick(POINT p) {
  if (!settingsView_) return false;
  if (pointInRect(p, settingsBackRect())) {
    if (settingsPage_ == SettingsPage::Detail) {
      if (activeConfigTarget_ == ConfigureTarget::Codex || activeConfigTarget_ == ConfigureTarget::Claude) {
        settingsPage_ = SettingsPage::Agent;
      } else {
        settingsPage_ = SettingsPage::Web;
      }
    } else if (settingsPage_ == SettingsPage::Agent || settingsPage_ == SettingsPage::Web) {
      settingsPage_ = SettingsPage::Root;
      activeConfigTarget_ = ConfigureTarget::None;
    } else {
      settingsView_ = false;
      if (expanded_ && !animating_) {
        expandedHeight_ = computeExpandedHeight();
        currentHeight_ = expandedHeight_;
        updateWindowGeometry();
      }
    }
    hoverAction_ = 0;
    return true;
  }

  int action = hitTestSettingsAction(p);
  bool changed = false;
  if (settingsPage_ == SettingsPage::Root) {
    if (action == 20) { settings_.agentMonitoringEnabled = !settings_.agentMonitoringEnabled; changed = true; }
    else if (action == 21) { settings_.webMonitoringEnabled = !settings_.webMonitoringEnabled; changed = true; }
    else if (action == 10) {
      settingsPage_ = SettingsPage::Agent;
      configPanelHint_ = L"Configure Agent sources.";
      return true;
    } else if (action == 11) {
      settingsPage_ = SettingsPage::Web;
      configPanelHint_ = L"Configure Web sources.";
      return true;
    }
  } else if (settingsPage_ == SettingsPage::Agent) {
    if (action == 50) { settings_.agentCodexEnabled = !settings_.agentCodexEnabled; changed = true; }
    else if (action == 51) { settings_.agentClaudeEnabled = !settings_.agentClaudeEnabled; changed = true; }
    else if (action == 60) {
      settingsPage_ = SettingsPage::Detail;
      activeConfigTarget_ = ConfigureTarget::Codex;
      configPanelHint_ = L"Codex/Agent: install Codex CLI or VSCode plugin, no executable path needed.";
      return true;
    } else if (action == 61) {
      settingsPage_ = SettingsPage::Detail;
      activeConfigTarget_ = ConfigureTarget::Claude;
      configPanelHint_ = L"Claude Agent: reserved for next release (Coming soon).";
      return true;
    }
  } else if (settingsPage_ == SettingsPage::Web) {
    if (action == 50) { settings_.webChatgptEnabled = !settings_.webChatgptEnabled; changed = true; }
    else if (action == 51) { settings_.webKimiEnabled = !settings_.webKimiEnabled; changed = true; }
    else if (action == 52) { settings_.webDoubaoEnabled = !settings_.webDoubaoEnabled; changed = true; }
    else if (action == 60) {
      settingsPage_ = SettingsPage::Detail;
      activeConfigTarget_ = ConfigureTarget::Chatgpt;
      configPanelHint_ = L"ChatGPT Web: load extension/chatgpt-monitor then refresh chatgpt.com tabs.";
      return true;
    } else if (action == 61) {
      settingsPage_ = SettingsPage::Detail;
      activeConfigTarget_ = ConfigureTarget::Kimi;
      configPanelHint_ = L"Kimi Web: reserved for next release (Coming soon).";
      return true;
    } else if (action == 62) {
      settingsPage_ = SettingsPage::Detail;
      activeConfigTarget_ = ConfigureTarget::Doubao;
      configPanelHint_ = L"Doubao Web: reserved for next release (Coming soon).";
      return true;
    }
  } else if (settingsPage_ == SettingsPage::Detail) {
    if (action == 31) {
    std::wstring cfg = configPath();
    std::filesystem::path logs = std::filesystem::path(cfg).parent_path().parent_path() / L"logs";
    ShellExecuteW(nullptr, L"open", logs.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return true;
    } else if (action == 32) {
    int result = MessageBoxW(
      hWnd_,
      L"Reset all monitoring settings to default values?",
      L"Reset settings",
      MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
    if (result != IDYES) {
      return true;
    }
    resetSettingsToDefault();
    activeConfigTarget_ = ConfigureTarget::None;
    configPanelHint_ = L"Select a Configure button to edit details.";
    return true;
    } else if (action == 33) {
    AgentEvent evt{};
    evt.source = "settings-test";
    evt.event = "settings_ping";
    evt.status = "thinking";
    evt.sessionId = "settings-test";
    evt.projectPath = "";
    evt.message = "Settings test event";
    evt.requiresAttention = false;
    state_.upsert(evt);
    notifyDataUpdated();
    configPanelHint_ = L"Test event sent to island pipeline.";
    return true;
    } else if (action == 40) {
    if (activeConfigTarget_ == ConfigureTarget::Chatgpt) {
      std::filesystem::path extDir = std::filesystem::current_path() / L"extension" / L"chatgpt-monitor";
      ShellExecuteW(nullptr, L"open", extDir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      configPanelHint_ = L"Opened extension/chatgpt-monitor. Load this folder in Edge/Chrome developer mode.";
    } else if (activeConfigTarget_ == ConfigureTarget::Codex) {
      std::filesystem::path guide = std::filesystem::current_path() / L"README.md";
      ShellExecuteW(nullptr, L"open", guide.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
      configPanelHint_ = L"Opened README with agent setup steps.";
    } else {
      configPanelHint_ = L"This source is reserved for a future release.";
    }
    return true;
    } else if (action == 41) {
    if (activeConfigTarget_ == ConfigureTarget::Chatgpt) {
      ShellExecuteW(nullptr, L"open", L"https://chatgpt.com", nullptr, nullptr, SW_SHOWNORMAL);
      configPanelHint_ = L"Opened chatgpt.com. Keep the tab active and send a prompt to validate monitoring.";
    } else {
      AgentEvent evt{};
      evt.source = "settings-test";
      evt.event = "settings_ping";
      evt.status = "thinking";
      evt.sessionId = "settings-test";
      evt.message = "Settings manual test";
      state_.upsert(evt);
      notifyDataUpdated();
      configPanelHint_ = L"Manual test event pushed.";
    }
    return true;
    }
  }

  if (changed) {
    saveSettings();
    return true;
  }
  return false;
}

void IslandWindow::drawSettingsBody(HDC hdc, RECT client) {
  HFONT titleFont = makeDisplayFont(42, 650);
  HFONT rowTitleFont = makeUiFont(28, 650);
  HFONT detailTitleFont = makeUiFont(28, 650);
  HFONT bodyFont = makeUiFont(16, 450);
  HFONT metaFont = makeUiFont(15, 450);
  HFONT buttonFont = makeUiFont(15, FW_SEMIBOLD);
  HFONT badgeFont = makeUiFont(14, FW_SEMIBOLD);
  HFONT old = static_cast<HFONT>(SelectObject(hdc, titleFont));

  RECT panel{ 14, headerHeight_ + 10, client.right - 14, client.bottom - 12 };
  drawRoundedRect(hdc, panel, 16, kBgTop, kBgTop);
  RECT back = settingsBackRect();
  drawRoundedRect(hdc, back, 10, hoverAction_ == 1 ? kSurfaceHigh : kSurfaceMuted, hoverAction_ == 1 ? kSurfaceHigh : kSurfaceMuted);
  SelectObject(hdc, bodyFont);
  SetTextColor(hdc, kTextPrimary);
  DrawTextW(hdc, L"<", -1, &back, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  std::wstring pageTitle = L"Settings";
  if (settingsPage_ == SettingsPage::Agent) pageTitle = L"Agent Monitoring";
  else if (settingsPage_ == SettingsPage::Web) pageTitle = L"Web Monitoring";
  else if (settingsPage_ == SettingsPage::Detail) {
    if (activeConfigTarget_ == ConfigureTarget::Codex) pageTitle = L"Codex";
    else if (activeConfigTarget_ == ConfigureTarget::Chatgpt) pageTitle = L"ChatGPT";
    else if (activeConfigTarget_ == ConfigureTarget::Claude) pageTitle = L"Claude";
    else if (activeConfigTarget_ == ConfigureTarget::Kimi) pageTitle = L"Kimi";
    else if (activeConfigTarget_ == ConfigureTarget::Doubao) pageTitle = L"Doubao";
  }

  SelectObject(hdc, titleFont);
  SetTextColor(hdc, kTextPrimary);
  TextOutW(hdc, 72, headerHeight_ + 18, pageTitle.c_str(), static_cast<int>(pageTitle.size()));

  auto rawSnapshot = state_.snapshot();
  bool codexActive = false;
  bool chatgptActive = false;
  auto now = std::chrono::system_clock::now();
  for (const auto& st : rawSnapshot) {
    if (sourceIsCodex(st.source)) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(now - st.updatedAt).count();
      if (age < 45) codexActive = true;
    }
    if (sourceIsChatgpt(st.source)) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(now - st.updatedAt).count();
      if (age < 45) chatgptActive = true;
    }
  }

  auto drawRootRow = [&](int idx, const wchar_t* icon, const wchar_t* title, const wchar_t* desc, bool on) {
    RECT row = settingRowRect(idx);
    RECT toggleRc = settingToggleRect(idx);
    RECT cfgRc = settingConfigRect(idx);
    bool hover = (hoverAction_ == 2 + idx);
    bool cfgHover = (hoverAction_ == 10 + idx);
    drawRoundedRect(hdc, row, 16, hover ? kSurfaceHigh : kSurfaceCard, hover ? kSurfaceHigh : kSurfaceCard);

    RECT iconBox{ row.left + 20, row.top + 22, row.left + 66, row.top + 68 };
    drawRoundedRect(hdc, iconBox, 12, RGB(229, 238, 255), RGB(229, 238, 255));
    if (idx == 0) {
      drawRobotFromSvgAsset(hdc, iconBox, kThinking);
    } else {
      drawBrowserFromSvgAsset(hdc, iconBox, kThinking);
    }

    SelectObject(hdc, rowTitleFont);
    SetTextColor(hdc, kTextPrimary);
    TextOutW(hdc, row.left + 82, row.top + 22, title, static_cast<int>(wcslen(title)));
    SelectObject(hdc, metaFont);
    SetTextColor(hdc, kTextMuted);
    TextOutW(hdc, row.left + 82, row.top + 54, desc, static_cast<int>(wcslen(desc)));
    drawRoundedRect(hdc, cfgRc, 12, cfgHover ? kThinkingChipBg : RGB(237, 243, 255), cfgHover ? kThinkingChipBg : RGB(237, 243, 255));
    SelectObject(hdc, buttonFont);
    SetTextColor(hdc, kThinking);
    DrawTextW(hdc, L"Configure", -1, &cfgRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    drawToggle(hdc, toggleRc, on);
  };

  auto drawModelRow = [&](int idx, const wchar_t* icon, const wchar_t* title, const wchar_t* desc, bool on) {
    RECT row = configChildRowRect(idx);
    RECT toggleRc = configChildToggleRect(idx);
    RECT cfgRc = configChildConfigureRect(idx);
    bool rowHover = (hoverAction_ == 50 + idx) || (hoverAction_ == 60 + idx);
    bool cfgHover = (hoverAction_ == 60 + idx);
    drawRoundedRect(hdc, row, 16, rowHover ? kSurfaceHigh : kSurfaceCard, rowHover ? kSurfaceHigh : kSurfaceCard);

    RECT iconBox{ row.left + 18, row.top + 20, row.left + 62, row.top + 64 };
    drawRoundedRect(hdc, iconBox, 12, RGB(229, 238, 255), RGB(229, 238, 255));
    std::wstring lowerTitle(title);
    std::transform(lowerTitle.begin(), lowerTitle.end(), lowerTitle.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    bool isWeb = (lowerTitle.find(L"chatgpt") != std::wstring::npos) || (lowerTitle.find(L"kimi") != std::wstring::npos) || (lowerTitle.find(L"doubao") != std::wstring::npos);
    if (isWeb) drawBrowserFromSvgAsset(hdc, iconBox, kThinking);
    else drawRobotFromSvgAsset(hdc, iconBox, kThinking);

    SelectObject(hdc, rowTitleFont);
    SetTextColor(hdc, kTextPrimary);
    TextOutW(hdc, row.left + 78, row.top + 18, title, static_cast<int>(wcslen(title)));
    SelectObject(hdc, metaFont);
    SetTextColor(hdc, kTextMuted);
    TextOutW(hdc, row.left + 78, row.top + 50, desc, static_cast<int>(wcslen(desc)));

    // Status badge near title, aligned to reference look.
    bool isCodex = (lowerTitle.find(L"codex") != std::wstring::npos);
    bool isChatgpt = (lowerTitle.find(L"chatgpt") != std::wstring::npos);
    bool connected = (isCodex && on && codexActive) || (isChatgpt && on && chatgptActive);
    bool comingSoon = !(isCodex || isChatgpt);
    std::wstring statusBadge = comingSoon ? L"Coming soon" : (connected ? L"Connected" : L"Waiting");
    COLORREF badgeBg = connected ? RGB(230, 252, 238) : RGB(236, 240, 247);
    COLORREF badgeText = connected ? RGB(0, 108, 73) : RGB(111, 118, 131);
    SelectObject(hdc, badgeFont);
    SIZE t{};
    GetTextExtentPoint32W(hdc, statusBadge.c_str(), static_cast<int>(statusBadge.size()), &t);
    RECT badge{ row.left + 82 + 180, row.top + 21, row.left + 82 + 180 + t.cx + 22, row.top + 47 };
    drawRoundedRect(hdc, badge, 11, badgeBg, badgeBg);
    SetTextColor(hdc, badgeText);
    DrawTextW(hdc, statusBadge.c_str(), -1, &badge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    drawRoundedRect(hdc, cfgRc, 12, cfgHover ? kThinkingChipBg : RGB(237, 243, 255), cfgHover ? kThinkingChipBg : RGB(237, 243, 255));
    SelectObject(hdc, buttonFont);
    SetTextColor(hdc, kThinking);
    DrawTextW(hdc, L"Configure", -1, &cfgRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    drawToggle(hdc, toggleRc, on);
  };

  if (settingsPage_ == SettingsPage::Root) {
    drawRootRow(0, L"\x2699", L"Agent Monitoring", L"Configure Agent source list.", settings_.agentMonitoringEnabled);
    drawRootRow(1, L"\x25CE", L"Web Monitoring", L"Configure Web source list.", settings_.webMonitoringEnabled);
  } else if (settingsPage_ == SettingsPage::Agent) {
    drawModelRow(0, L"\x25A3", L"Codex", L"CLI + VSCode event source", settings_.agentCodexEnabled);
    drawModelRow(1, L"\x25A3", L"Claude", L"Coming soon", settings_.agentClaudeEnabled);
  } else if (settingsPage_ == SettingsPage::Web) {
    drawModelRow(0, L"\x25CE", L"ChatGPT", L"chatgpt.com browser monitor", settings_.webChatgptEnabled);
    drawModelRow(1, L"\x25CE", L"Kimi", L"Coming soon", settings_.webKimiEnabled);
    drawModelRow(2, L"\x25CE", L"Doubao", L"Coming soon", settings_.webDoubaoEnabled);
  } else {
    RECT detailPanel{ 34, headerHeight_ + 86, client.right - 24, headerHeight_ + 602 };
    drawRoundedRect(hdc, detailPanel, 14, kSurfaceCard, kSurfaceCard);
    SelectObject(hdc, detailTitleFont);
    SetTextColor(hdc, kTextPrimary);
    TextOutW(hdc, 52, headerHeight_ + 106, L"Source Details", 14);
    SelectObject(hdc, metaFont);
    SetTextColor(hdc, kTextMuted);
    std::wstring hint = configPanelHint_;
    if (hint.size() > 120) hint = hint.substr(0, 120) + L"...";
    TextOutW(hdc, 52, headerHeight_ + 132, hint.c_str(), static_cast<int>(hint.size()));

    COLORREF healthColor = RGB(132, 139, 154);
    std::wstring healthLine = L"Coming soon";
    if (activeConfigTarget_ == ConfigureTarget::Codex) {
      healthColor = codexActive ? RGB(25, 152, 98) : RGB(147, 57, 0);
      healthLine = codexActive ? L"Connected, waiting for events" : L"No recent Codex events";
    } else if (activeConfigTarget_ == ConfigureTarget::Chatgpt) {
      healthColor = chatgptActive ? RGB(25, 152, 98) : RGB(147, 57, 0);
      healthLine = chatgptActive ? L"Extension detected and active" : L"Extension installed but no recent events";
    }
    drawStatusDot(hdc, 58, headerHeight_ + 166, healthColor, 4, false);
    SetTextColor(hdc, healthColor);
    TextOutW(hdc, 70, headerHeight_ + 158, healthLine.c_str(), static_cast<int>(healthLine.size()));

    RECT cfgPrimary = configPrimaryRect();
    RECT cfgSecondary = configSecondaryRect();
    std::wstring primaryText = L"Open setup guide";
    std::wstring secondaryText = L"Run test event";
    if (activeConfigTarget_ == ConfigureTarget::Chatgpt) {
      primaryText = L"Open extension folder";
      secondaryText = L"Open chatgpt.com";
    } else if (activeConfigTarget_ == ConfigureTarget::Claude || activeConfigTarget_ == ConfigureTarget::Kimi || activeConfigTarget_ == ConfigureTarget::Doubao) {
      primaryText = L"View placeholder";
      secondaryText = L"Run test event";
    }
    drawRoundedRect(hdc, cfgPrimary, 10, hoverAction_ == 40 ? RGB(189, 210, 253) : kThinkingChipBg, hoverAction_ == 40 ? RGB(189, 210, 253) : kThinkingChipBg);
    drawRoundedRect(hdc, cfgSecondary, 10, hoverAction_ == 41 ? kSurfaceHigh : kSurfaceCard, hoverAction_ == 41 ? kSurfaceHigh : kSurfaceCard);
    SetTextColor(hdc, kThinking);
    DrawTextW(hdc, primaryText.c_str(), -1, &cfgPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(hdc, kTextPrimary);
    DrawTextW(hdc, secondaryText.c_str(), -1, &cfgSecondary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    RECT logsBtn = openLogsRect();
    drawRoundedRect(hdc, logsBtn, 12, hoverAction_ == 31 ? kThinkingChipBg : kSurfaceCard, hoverAction_ == 31 ? kThinkingChipBg : kSurfaceCard);
    SetTextColor(hdc, kThinking);
    DrawTextW(hdc, L"Open logs folder", -1, &logsBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    RECT resetBtn = resetRect();
    drawRoundedRect(hdc, resetBtn, 12, hoverAction_ == 32 ? RGB(255, 230, 228) : RGB(255, 240, 238), hoverAction_ == 32 ? RGB(255, 230, 228) : RGB(255, 240, 238));
    SetTextColor(hdc, RGB(188, 43, 43));
    DrawTextW(hdc, L"Reset to default", -1, &resetBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    RECT testBtn = testConnectionRect();
    drawRoundedRect(hdc, testBtn, 12, hoverAction_ == 33 ? kThinkingChipBg : kSurfaceCard, hoverAction_ == 33 ? kThinkingChipBg : kSurfaceCard);
    SetTextColor(hdc, kThinking);
    DrawTextW(hdc, L"Test connection", -1, &testBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  SelectObject(hdc, old);
  DeleteObject(titleFont);
  DeleteObject(rowTitleFont);
  DeleteObject(detailTitleFont);
  DeleteObject(bodyFont);
  DeleteObject(metaFont);
  DeleteObject(buttonFont);
  DeleteObject(badgeFont);
}

void IslandWindow::beginDrag() {
  ReleaseCapture();
  SendMessage(hWnd_, WM_NCLBUTTONDOWN, HTCAPTION, 0);
}

RECT IslandWindow::toggleButtonRect() const {
  RECT rc{};
  GetClientRect(hWnd_, &rc);
  return RECT{ rc.right - 42, 10, rc.right - 12, 36 };
}

RECT IslandWindow::settingsButtonRect() const {
  RECT rc{};
  GetClientRect(hWnd_, &rc);
  return RECT{ rc.right - 74, 10, rc.right - 46, 36 };
}

bool IslandWindow::pointInRect(POINT p, RECT r) const {
  return p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom;
}

