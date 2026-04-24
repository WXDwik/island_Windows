#include "EventBridge.h"
#include "IslandWindow.h"
#include "Model.h"

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace {
class AdapterHubProcess {
public:
  ~AdapterHubProcess() {
    stop();
  }

  void startIfNeeded() {
    if (isPortListening(18900)) {
      return;
    }

    wchar_t modulePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
      return;
    }

    fs::path exeDir = fs::path(modulePath).parent_path();
    fs::path root = exeDir / L".." / L".." / L"..";
    root = fs::weakly_canonical(root);
    fs::path script = root / L"python" / L"adapter_hub.py";
    if (!fs::exists(script)) {
      return;
    }

    std::wstring command = L"python -u \"" + script.wstring() + L"\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = command;
    std::wstring workDir = root.wstring();
    if (!CreateProcessW(
          nullptr,
          mutableCmd.data(),
          nullptr,
          nullptr,
          FALSE,
          CREATE_NO_WINDOW,
          nullptr,
          workDir.c_str(),
          &si,
          &pi)) {
      return;
    }

    process_ = pi;
    CloseHandle(process_.hThread);
    // Do not block UI thread here. Adapter can finish booting in background.
  }

  void stop() {
    if (process_.hProcess) {
      TerminateProcess(process_.hProcess, 0);
      CloseHandle(process_.hProcess);
      process_.hProcess = nullptr;
    }
  }

private:
  bool isPortListening(unsigned short port) {
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
      return false;
    }

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
      WSACleanup();
      return false;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    bool ok = connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
    closesocket(sock);
    WSACleanup();
    return ok;
  }

  PROCESS_INFORMATION process_{};
};
}

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int) {
  SetProcessDPIAware();

  SharedState state;
  IslandWindow window(hInstance, state);
  if (!window.create()) {
    MessageBoxW(nullptr, L"Failed to create Island 2.0 window.", L"Error", MB_ICONERROR);
    return 1;
  }

  EventBridge bridge;
  if (!bridge.start(18901, [&](const AgentEvent& evt) {
    state.upsert(evt);
    window.notifyDataUpdated();
  })) {
    MessageBoxW(nullptr, L"Failed to start local event bridge on 127.0.0.1:18901", L"Error", MB_ICONERROR);
    return 1;
  }

  AdapterHubProcess adapter;
  adapter.startIfNeeded();

  int code = window.run();
  adapter.stop();
  bridge.stop();
  return code;
}
