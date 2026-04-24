#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <mutex>
#include <chrono>
#include <algorithm>
#include <cctype>
#include <utility>

struct AgentEvent {
  std::string source;
  std::string event;
  std::string status;
  std::string sessionId;
  std::string projectPath;
  std::string message;
  bool requiresAttention = false;
};

struct AgentState {
  std::string key;
  std::string source;
  std::string status;
  std::string sessionId;
  std::string projectPath;
  std::string lastEvent;
  std::string message;
  bool requiresAttention = false;
  bool cliOpen = false;
  bool vscodeOpen = false;
  std::chrono::system_clock::time_point updatedAt;
};

class SharedState {
public:
  void upsert(const AgentEvent& evt) {
    std::lock_guard<std::mutex> lock(mu_);
    const std::string key = makeKey(evt);
    if (evt.status == "closed" || evt.event == "closed") {
      auto it = agents_.find(key);
      if (it == agents_.end() && !evt.sessionId.empty()) {
        it = findBySessionId(evt.sessionId);
      }
      if (it == agents_.end()) return;

      markClosed(it->second, evt.source);

      if (!it->second.cliOpen && !it->second.vscodeOpen) {
        agents_.erase(it);
      }
      return;
    }

    auto it = agents_.find(key);
    if (it == agents_.end() && !evt.sessionId.empty()) {
      auto old = findBySessionId(evt.sessionId);
      if (old != agents_.end()) {
        if (old->first != key) {
          AgentState moved = old->second;
          agents_.erase(old);
          moved.key = key;
          it = agents_.emplace(key, std::move(moved)).first;
        } else {
          it = old;
        }
      }
    }
    if (it == agents_.end()) {
      it = agents_.emplace(key, AgentState{}).first;
    }

    AgentState& st = it->second;
    st.key = key;
    st.source = evt.source;
    st.status = evt.status;
    st.sessionId = evt.sessionId;
    st.projectPath = evt.projectPath;
    st.lastEvent = evt.event;
    st.message = evt.message;
    st.requiresAttention = evt.requiresAttention;
    if (evt.source == "codex-cli") st.cliOpen = true;
    if (evt.source == "codex-vscode") st.vscodeOpen = true;
    st.updatedAt = std::chrono::system_clock::now();
  }

  std::vector<AgentState> snapshot() const {
    std::lock_guard<std::mutex> lock(mu_);
    const auto now = std::chrono::system_clock::now();
    constexpr long long kKeepAliveSec = 24 * 60 * 60;  // keep cards for a full day
    std::vector<AgentState> out;
    out.reserve(agents_.size());
    for (const auto& kv : agents_) {
      const auto& st = kv.second;
      const auto ageSec = std::chrono::duration_cast<std::chrono::seconds>(now - st.updatedAt).count();
      if (ageSec <= kKeepAliveSec) {
        out.push_back(st);
      }
    }
    return out;
  }

private:
  static void markClosed(AgentState& st, const std::string& source) {
    if (source == "codex-cli") {
      st.cliOpen = false;
      return;
    }
    if (source == "codex-vscode") {
      st.vscodeOpen = false;
      return;
    }
    st.cliOpen = false;
    st.vscodeOpen = false;
  }

  std::unordered_map<std::string, AgentState>::iterator findBySessionId(const std::string& sid) {
    if (sid.empty()) return agents_.end();
    return std::find_if(agents_.begin(), agents_.end(), [&](const auto& kv) {
      return kv.second.sessionId == sid;
    });
  }

  static std::string normalizePath(std::string value) {
    std::replace(value.begin(), value.end(), '/', '\\');
    while (value.size() > 1 && (value.back() == '\\' || value.back() == '/')) {
      value.pop_back();
    }
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
      return static_cast<char>(std::tolower(ch));
    });
    return value;
  }

  static std::string makeKey(const AgentEvent& evt) {
    if (!evt.projectPath.empty()) {
      return "path|" + normalizePath(evt.projectPath);
    }
    if (!evt.sessionId.empty()) {
      return "session|" + evt.sessionId;
    }
    return "source|" + evt.source;
  }

  mutable std::mutex mu_;
  std::unordered_map<std::string, AgentState> agents_;
};
