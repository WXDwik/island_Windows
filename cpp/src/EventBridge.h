#pragma once

#include "Model.h"
#include <functional>
#include <thread>
#include <atomic>

class EventBridge {
public:
  using EventCallback = std::function<void(const AgentEvent&)>;

  EventBridge();
  ~EventBridge();

  bool start(unsigned short port, EventCallback cb);
  void stop();

private:
  void acceptLoop();
  void handleClient(unsigned long long clientSocket);
  AgentEvent parseEventLine(const std::string& line) const;

  std::string extractString(const std::string& json, const char* key) const;
  bool extractBool(const std::string& json, const char* key, bool fallback) const;

  std::atomic<bool> running_{false};
  unsigned short port_{0};
  EventCallback callback_;
  std::thread acceptThread_;
  unsigned long long listenSocket_{0};
};
