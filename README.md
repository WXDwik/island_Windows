# Island 2.0 (C++ + Python)

一个基于 `C++(Win32)` + `Python` 的 Windows 灵动岛应用重构版。

## 目标

- C++: 负责窗口、动画基础、点击/拖动、置顶、托盘扩展入口
- Python: 负责 hook 适配与事件聚合（Claude/Codex/网页模型适配器）
- 本地事件协议: Python 通过 TCP(`127.0.0.1:18901`) 推送标准事件给 C++

## 已修复的关键 Bug

- 透明空白区域遮挡点击
  - 现在窗口大小始终和视觉内容一致，不再保留大面积不可见命中区。
- 无法拖动或拖动不稳定
  - 折叠态可整块拖动，展开态仅顶部标题区域拖动，使用系统拖拽消息。

## 目录结构

```text
island_2.0/
  cpp/                  # C++ Win32 主程序
    src/
      main.cpp
      IslandWindow.h/.cpp
      EventBridge.h/.cpp
      Model.h
  python/
    adapter_hub.py      # HTTP hooks -> TCP bridge
    requirements.txt
  hooks/
    vibe-island-hook.ps1
  scripts/
    dev-run.ps1         # 一键编译 + 启动
  CMakeLists.txt
```

## 运行方式

1. 安装依赖

- Visual Studio 2022 C++ Build Tools
- CMake 3.20+
- Python 3.10+

2. 开发运行（PowerShell）

```powershell
cd E:\island\island_2.0
powershell -ExecutionPolicy Bypass -File .\scripts\dev-run.ps1
```

该脚本会：

- CMake 构建 C++ 程序
- 启动 Python `adapter_hub.py --mock`
- 启动 `island_2_0.exe`

## Hook 接入

Python 服务默认监听：

- `POST http://127.0.0.1:18900/hooks/event`
- `POST http://127.0.0.1:18900/hooks/permission`

`hooks/vibe-island-hook.ps1` 会把 CLI 的 stdin JSON 转发到上述接口。

## 事件协议（Python -> C++）

单行 JSON（NDJSON），字段示例：

```json
{
  "source": "codex",
  "event": "pretooluse",
  "status": "waiting",
  "session_id": "abc",
  "message": "permission needed",
  "requires_attention": true
}
```

## 后续建议

1. 把当前 Win32 GDI UI 升级为 Qt Quick（保留 C++主控不变）
2. Python adapter 拆分为 `adapters/codex.py`、`adapters/claude.py`、`adapters/web/*.py`
3. 增加 SQLite 会话存档与通知中心

## ChatGPT Web Monitor (MVP)

A minimal browser extension is included under:

- `extension/chatgpt-monitor/manifest.json`
- `extension/chatgpt-monitor/background.js`
- `extension/chatgpt-monitor/content.js`

Current capability:

- Count how many ChatGPT tabs are open (`chatgpt.com` / `chat.openai.com`)
- Count how many conversations are in progress (`thinking`)
- Send aggregate state to `http://127.0.0.1:18900/hooks/event`

Load extension in Chrome/Edge:

1. Open extension management page and enable Developer mode.
2. Click "Load unpacked".
3. Select folder: `E:\island\island_2.0\extension\chatgpt-monitor`.
4. Keep `python/adapter_hub.py` running.
