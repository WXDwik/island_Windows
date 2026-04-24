# Vibe Island 设置页功能说明（给设计 AI）

> 目标：定义“设置页面”需要承载的功能、交互与状态，供后续 UI 设计与实现对齐。

## 1. 设计范围与目标

设置页用于让用户管理“要不要监控哪些来源”，并查看各来源接入状态。当前优先支持：

- `Codex`（已接入）
- `ChatGPT Web`（已接入 MVP）
- `Claude`（预留）
- `国内 Agent`（预留：如 Kimi / 豆包 / 通义）

设置页核心目标：

1. 用户一眼看清哪些来源已启用/未启用。
2. 用户可以直接开关监控，不需要改配置文件。
3. 用户能看到每个来源的“连接状态/错误状态”。
4. 为后续扩展更多 Agent 与网站保留结构。

---

## 2. 入口与导航

### 2.1 入口位置

- 在展开态右上角，`X` 关闭按钮左侧增加一个设置按钮（图标来源：`svg/设置.svg`）。
- 点击设置按钮：打开设置页面（建议为当前窗口内页面切换，不新开系统窗口）。

### 2.2 导航行为

- 设置页右上角保留返回按钮（或“完成/返回”操作）。
- 关闭整个程序仍由 `X` 按钮负责。

---

## 3. 信息架构（页面结构）

设置页建议分为 4 个区块：

1. **总开关区**
2. **Agent 监控区**
3. **Web 监控区**
4. **高级与诊断区**

### 3.1 总开关区

字段：

- `Enable Vibe Island Monitoring`（总开关）

行为：

- 关闭时：所有来源监控暂停，UI 显示“监控已暂停”。
- 打开时：恢复此前每个来源各自开关状态。

---

### 3.2 Agent 监控区

每个来源一张卡片（统一组件），包含：

- 来源名称（如 Codex / Claude / Kimi Agent）
- 来源类型标签：`Agent`
- 启用开关（On/Off）
- 连接状态（Connected / Not Connected / Error）
- 可选“配置”入口（仅对需要参数的来源显示）

#### 3.2.1 Codex（已实现优先）

展示内容：

- `Enable Codex Monitoring` 开关
- `Source mode`（CLI / VSCode / Both）
- 状态文案（如：`Listening on local events`）

交互：

- 关闭后，岛上不再显示 Codex 任务。
- 打开后，自动恢复监听。

#### 3.2.2 Claude / 国内 Agent（预留）

展示内容：

- 开关可见
- 状态显示 `Not configured` 或 `Coming soon`

交互：

- 打开但未配置时，弹出“需要配置”的引导（不直接报错）。

---

### 3.3 Web 监控区

每个站点一张卡片，包含：

- 站点名称（ChatGPT / Claude Web / Kimi / 豆包）
- 来源类型标签：`Web`
- 启用开关
- 扩展状态（Installed / Not installed / Permission blocked）
- 可选“测试连接”按钮

#### 3.3.1 ChatGPT Web（已实现优先）

展示内容：

- `Enable ChatGPT Web Monitoring` 开关
- 浏览器扩展状态：
  - `Extension detected`
  - `Extension not detected`
- 统计摘要（可选）：`N tabs detected`

交互：

- 关闭开关：即使浏览器有会话，也不在岛上显示。
- 打开开关：恢复接收扩展上报。

#### 3.3.2 其他 Web 站点（预留）

- 先展示开关 + `Coming soon`。
- 后续接入时复用 ChatGPT 卡片结构。

---

### 3.4 高级与诊断区

建议包含：

- `Show debug logs`（开关）
- `Open logs folder`（按钮）
- `Test event pipeline`（按钮，发送一条测试事件到岛）
- `Reset to default`（按钮）

交互要求：

- `Reset to default` 需二次确认弹窗。

---

## 4. 关键交互流程

## 4.1 首次进入设置页

1. 读取本地配置。
2. 展示各来源当前开关状态。
3. 异步探测运行状态（扩展是否在线、端口是否可达）。

## 4.2 用户切换来源开关

1. 用户点开关。
2. UI 立即更新开关视觉（乐观更新）。
3. 持久化配置。
4. 若失败：回滚开关并显示错误 toast。

## 4.3 用户点击“测试连接”

1. 发本地测试事件。
2. 若岛收到并回显，显示 success。
3. 超时显示失败，并给出排查建议。

---

## 5. 状态与反馈规范

每个来源都应有统一状态枚举：

- `enabled + healthy`
- `enabled + degraded`
- `enabled + error`
- `disabled`
- `not configured`

视觉建议：

- Healthy：绿色点
- Degraded：黄色点
- Error：红色点
- Disabled：灰色点

文案短句示例：

- `Connected`
- `Waiting for events`
- `Extension not detected`
- `Permission required`

---

## 6. 配置数据模型（实现参考）

```json
{
  "global_enabled": true,
  "agent": {
    "codex": {
      "enabled": true,
      "mode": "both"
    },
    "claude": {
      "enabled": false
    },
    "kimi_agent": {
      "enabled": false
    }
  },
  "web": {
    "chatgpt": {
      "enabled": true
    },
    "claude_web": {
      "enabled": false
    },
    "kimi": {
      "enabled": false
    },
    "doubao": {
      "enabled": false
    }
  },
  "debug": {
    "show_logs": false
  }
}
```

---

## 7. 约束与边界场景

1. 用户关闭总开关后，不应再弹任务提醒。
2. 某来源开关关闭时，该来源所有活跃卡片应在短时间内移除。
3. 扩展在线但无页面时，状态应是 `Connected, 0 tabs`，不是 Error。
4. 配置项变更要实时生效，不要求重启程序。

---

## 8. 后续迭代建议（给设计 AI 可预留）

1. 来源排序（拖拽优先级）
2. 提醒策略（仅 Finish / 仅 Attention / 全部）
3. 多浏览器支持（Edge/Chrome 分开状态）
4. 账号维度（同站点多账号区分）

---

## 9. 本阶段必须落地（MVP）

1. 设置入口按钮（`设置.svg`）放在 `X` 左侧。
2. 设置页基础框架 + 两大分组（Agent / Web）。
3. Codex 开关、ChatGPT Web 开关可用。
4. 状态显示与错误提示可见。
5. 配置持久化（下次启动保持）。
