#pragma once

#include "Model.h"
#include <windows.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct AppSettings {
  bool globalEnabled = true;
  bool agentMonitoringEnabled = true;
  bool agentCodexEnabled = true;
  bool webMonitoringEnabled = true;
  bool webChatgptEnabled = true;
  bool agentClaudeEnabled = false;
  bool webKimiEnabled = false;
  bool webDoubaoEnabled = false;
};

enum class ConfigureTarget : int {
  None = 0,
  Codex = 1,
  Chatgpt = 2,
  Claude = 3,
  Kimi = 4,
  Doubao = 5
};

enum class SettingsPage : int {
  Root = 0,
  Agent = 1,
  Web = 2,
  Detail = 3
};

class IslandWindow {
public:
  explicit IslandWindow(HINSTANCE instance, SharedState& state);
  ~IslandWindow();

  bool create();
  int run();
  void notifyDataUpdated();

private:
  static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
  LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

  void applyWindowShape();
  void updateWindowGeometry();
  void startToggleAnimation(bool expand);
  void onAnimationTick();
  double easeSpring(double t) const;
  int computeExpandedHeight() const;

  void paint(HDC hdc);
  void drawHeader(HDC hdc, RECT client);
  void drawCapsuleBackground(HDC hdc, RECT client, int radius);
  void drawStatusDot(HDC hdc, int cx, int cy, COLORREF color, int baseRadius, bool pulsing);
  void drawRoundedPill(HDC hdc, RECT rc, COLORREF fill, COLORREF border, COLORREF text, const std::wstring& label, HFONT font);
  void drawCollapsedBody(HDC hdc, RECT client);
  void drawExpandedBody(HDC hdc, RECT client);
  void drawSettingsBody(HDC hdc, RECT client);
  void drawToggle(HDC hdc, RECT rc, bool on);
  void refreshDerivedState();
  void loadSettings();
  void saveSettings() const;
  void resetSettingsToDefault();
  std::wstring configPath() const;
  std::vector<AgentState> filteredSnapshot() const;
  void beginDrag();
  RECT toggleButtonRect() const;
  RECT settingsButtonRect() const;
  bool pointInRect(POINT p, RECT r) const;
  bool handleSettingsClick(POINT p);
  RECT settingsBackRect() const;
  RECT settingRowRect(int rowIndex) const;
  RECT settingToggleRect(int rowIndex) const;
  RECT settingConfigRect(int rowIndex) const;
  RECT configChildRowRect(int rowIndex) const;
  RECT configChildToggleRect(int rowIndex) const;
  RECT configChildConfigureRect(int rowIndex) const;
  RECT openLogsRect() const;
  RECT resetRect() const;
  RECT testConnectionRect() const;
  RECT configPrimaryRect() const;
  RECT configSecondaryRect() const;
  int hitTestSettingsAction(POINT p) const;

  HINSTANCE hInstance_{nullptr};
  HWND hWnd_{nullptr};
  SharedState& state_;
  AppSettings settings_{};

  bool expanded_{false};
  bool targetExpanded_{false};
  bool animating_{false};
  bool settingsView_{false};
  bool pointerDown_{false};
  bool pointerMoved_{false};
  bool pressOnHeader_{false};
  bool pressWhileCollapsed_{false};
  bool pressOnClose_{false};
  bool pressOnSettings_{false};
  POINT pressPoint_{0, 0};
  uint64_t pressStartMs_{0};
  int dragThresholdPx_{7};
  uint64_t clickMaxMs_{320};
  int hoverAction_{0};
  SettingsPage settingsPage_{SettingsPage::Root};
  ConfigureTarget activeConfigTarget_{ConfigureTarget::None};
  std::wstring configPanelHint_{L"Select a Configure button to edit details."};

  int collapsedWidth_{520};
  int collapsedHeight_{102};
  int expandedWidth_{760};
  int expandedHeight_{500};
  int minExpandedHeight_{230};
  int maxExpandedHeight_{760};
  int headerHeight_{46};
  int currentWidth_{520};
  int currentHeight_{102};
  int currentRadius_{28};
  int expandedRadius_{20};
  int collapsedRadius_{28};
  uint64_t animStartMs_{0};
  uint64_t animDurationMs_{280};
  uint64_t completionToastUntilMs_{0};
  std::wstring completionToastText_{};
  std::unordered_map<std::string, std::string> lastStatusByKey_;

  static constexpr UINT WM_APP_STATE_UPDATED = WM_APP + 1;
  static constexpr UINT_PTR kAnimTimerId = 1;
};
