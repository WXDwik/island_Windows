#include "EventBridge.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <string>
#include <vector>
#include <algorithm>
#include <cctype>

namespace {
constexpr unsigned long long INVALID_SOCKET_ULL = static_cast<unsigned long long>(~0ULL);

std::string trim(std::string s) {
  auto notSpace = [](unsigned char ch) { return !std::isspace(ch); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
  s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
  return s;
}
}

EventBridge::EventBridge() = default;

EventBridge::~EventBridge() {
  stop();
}

bool EventBridge::start(unsigned short port, EventCallback cb) {
  if (running_) return true;

  WSADATA wsaData{};
  if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
    return false;
  }

  SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (listenSock == INVALID_SOCKET) {
    WSACleanup();
    return false;
  }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

  if (bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
    closesocket(listenSock);
    WSACleanup();
    return false;
  }

  if (listen(listenSock, SOMAXCONN) == SOCKET_ERROR) {
    closesocket(listenSock);
    WSACleanup();
    return false;
  }

  callback_ = std::move(cb);
  port_ = port;
  running_ = true;
  listenSocket_ = static_cast<unsigned long long>(listenSock);
  acceptThread_ = std::thread(&EventBridge::acceptLoop, this);
  return true;
}

void EventBridge::stop() {
  if (!running_) return;
  running_ = false;

  if (listenSocket_ != INVALID_SOCKET_ULL) {
    closesocket(static_cast<SOCKET>(listenSocket_));
    listenSocket_ = INVALID_SOCKET_ULL;
  }

  if (acceptThread_.joinable()) {
    acceptThread_.join();
  }

  WSACleanup();
}

void EventBridge::acceptLoop() {
  SOCKET listenSock = static_cast<SOCKET>(listenSocket_);
  while (running_) {
    SOCKET client = accept(listenSock, nullptr, nullptr);
    if (client == INVALID_SOCKET) {
      if (!running_) break;
      continue;
    }

    std::thread(&EventBridge::handleClient, this, static_cast<unsigned long long>(client)).detach();
  }
}

void EventBridge::handleClient(unsigned long long clientSocket) {
  SOCKET sock = static_cast<SOCKET>(clientSocket);
  std::string buffer;
  buffer.reserve(4096);

  char chunk[2048];
  while (running_) {
    int bytes = recv(sock, chunk, static_cast<int>(sizeof(chunk)), 0);
    if (bytes <= 0) break;
    buffer.append(chunk, chunk + bytes);

    size_t pos = 0;
    while (true) {
      size_t newline = buffer.find('\n', pos);
      if (newline == std::string::npos) {
        buffer.erase(0, pos);
        break;
      }
      std::string line = trim(buffer.substr(pos, newline - pos));
      pos = newline + 1;
      if (line.empty()) continue;

      AgentEvent evt = parseEventLine(line);
      if (!evt.source.empty() && callback_) {
        callback_(evt);
      }
    }
  }

  closesocket(sock);
}

AgentEvent EventBridge::parseEventLine(const std::string& line) const {
  AgentEvent evt{};
  evt.source = extractString(line, "source");
  evt.event = extractString(line, "event");
  evt.status = extractString(line, "status");
  evt.sessionId = extractString(line, "session_id");
  evt.projectPath = extractString(line, "project_path");
  evt.message = extractString(line, "message");
  evt.requiresAttention = extractBool(line, "requires_attention", false);

  if (evt.status.empty()) {
    if (evt.event == "permission" || evt.event == "question") evt.status = "waiting";
    else if (evt.event == "error") evt.status = "error";
    else if (evt.event == "done" || evt.event == "stop") evt.status = "done";
    else evt.status = "thinking";
  }
  return evt;
}

std::string EventBridge::extractString(const std::string& json, const char* key) const {
  std::string pattern = "\"";
  pattern += key;
  pattern += "\"";
  size_t keyPos = json.find(pattern);
  if (keyPos == std::string::npos) return {};

  size_t colon = json.find(':', keyPos + pattern.size());
  if (colon == std::string::npos) return {};

  size_t start = json.find('"', colon + 1);
  if (start == std::string::npos) return {};
  start += 1;

  size_t end = start;
  while (end < json.size()) {
    if (json[end] == '"' && json[end - 1] != '\\') break;
    ++end;
  }
  if (end >= json.size()) return {};
  return json.substr(start, end - start);
}

bool EventBridge::extractBool(const std::string& json, const char* key, bool fallback) const {
  std::string pattern = "\"";
  pattern += key;
  pattern += "\"";
  size_t keyPos = json.find(pattern);
  if (keyPos == std::string::npos) return fallback;

  size_t colon = json.find(':', keyPos + pattern.size());
  if (colon == std::string::npos) return fallback;

  size_t valueStart = json.find_first_not_of(" \t\r\n", colon + 1);
  if (valueStart == std::string::npos) return fallback;
  if (json.compare(valueStart, 4, "true") == 0) return true;
  if (json.compare(valueStart, 5, "false") == 0) return false;
  return fallback;
}
