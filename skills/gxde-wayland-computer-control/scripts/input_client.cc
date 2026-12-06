// Copyright 2026 GXDE OS Team
// SPDX-License-Identifier: Apache-2.0
#include <poll.h>
#include <unistd.h>
#include <wayland-client.h>

#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "generated/gxde_ai_input_client.h"

namespace {

// Owns one Wayland connection and its optional authorized AI seat.
// Destruction disconnects and releases the seat on every exit path.
class Client {
 public:
  Client() = default;
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;
  ~Client();

  // Probe only enumerates globals; otherwise request one authorized seat.
  int Execute(bool probe);

 private:
  static void OnGlobal(void* data, wl_registry* registry, uint32_t name,
                       const char* interface, uint32_t version);
  static void OnGlobalRemoved(void* data, wl_registry* registry, uint32_t name);
  static void OnReady(void* data, gxde_ai_input_use_session_v1* session,
                      uint32_t seat);
  static void OnPosition(void* data, gxde_ai_input_use_session_v1* session,
                         wl_fixed_t x, wl_fixed_t y);
  static void OnClosed(void* data, gxde_ai_input_use_session_v1* session,
                       uint32_t reason);
  void HandleCommand(const char* line);
  int Run();
  bool ReadCommands();

  static constexpr wl_registry_listener kRegistryListener = {OnGlobal,
                                                             OnGlobalRemoved};
  static constexpr gxde_ai_input_use_session_v1_listener kSessionListener = {
      OnReady, OnPosition, OnClosed};

  wl_display* display_ = nullptr;
  wl_registry* registry_ = nullptr;
  gxde_ai_input_use_manager_v1* manager_ = nullptr;
  gxde_ai_input_use_session_v1* session_ = nullptr;
  uint32_t registry_name_ = 0;
  uint32_t version_ = 0;
  bool ready_ = false;
  bool done_ = false;
  int status_ = 0;
  std::string command_line_;
  bool command_overflow_ = false;
};

Client::~Client() {
  if (display_ == nullptr) return;
  if (session_ != nullptr) gxde_ai_input_use_session_v1_destroy(session_);
  if (manager_ != nullptr) gxde_ai_input_use_manager_v1_destroy(manager_);
  if (registry_ != nullptr) wl_registry_destroy(registry_);
  wl_display_flush(display_);
  wl_display_disconnect(display_);
}

// Only the async-signal-safe handler writes this flag.
volatile sig_atomic_t interrupted = 0;
static void HandleSignal(int signal_number) { interrupted = signal_number; }
static void ReportError(const char* code) {
  printf("{\"event\":\"error\",\"code\":\"%s\"}\n", code);
}
static int64_t MonotonicMilliseconds() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
void Client::OnGlobal(void* data, wl_registry*, uint32_t name,
                      const char* interface, uint32_t version) {
  auto* client = static_cast<Client*>(data);
  if (strcmp(interface, "gxde_ai_input_use_manager_v1") == 0 &&
      client->registry_name_ == 0) {
    client->registry_name_ = name;
    client->version_ = version;
  }
}
void Client::OnGlobalRemoved(void* data, wl_registry*, uint32_t name) {
  auto* client = static_cast<Client*>(data);
  if (name == client->registry_name_) client->registry_name_ = 0;
}
void Client::OnReady(void* data, gxde_ai_input_use_session_v1*, uint32_t seat) {
  auto* client = static_cast<Client*>(data);
  client->ready_ = true;
  printf("{\"event\":\"ready\",\"seat_name\":%u}\n", seat);
}
void Client::OnPosition(void*, gxde_ai_input_use_session_v1*, wl_fixed_t x,
                        wl_fixed_t y) {
  printf("{\"event\":\"position\",\"x\":%.17g,\"y\":%.17g}\n",
         wl_fixed_to_double(x), wl_fixed_to_double(y));
}
void Client::OnClosed(void* data, gxde_ai_input_use_session_v1*,
                      uint32_t reason) {
  static constexpr const char* kReasons[] = {
      "unavailable", "busy", "inactive", "denied", "timed_out", "revoked"};
  auto* client = static_cast<Client*>(data);
  printf("{\"event\":\"closed\",\"reason\":%u,\"name\":\"%s\"}\n", reason,
         reason < 6 ? kReasons[reason] : "unknown");
  client->ready_ = false;
  client->done_ = true;
  client->status_ = 3;
}

static bool ParseFixed(const char* text, wl_fixed_t* result) {
  char* end;
  errno = 0;
  const double value = strtod(text, &end);
  // Wayland fixed is signed 24.8, not an arbitrary floating-point value.
  if (errno || end == text || *end || !std::isfinite(value) ||
      value < -8388608.0 || value > 8388607.99609375)
    return false;
  *result = wl_fixed_from_double(value);
  return true;
}
static bool ParseCode(const char* text, uint32_t max, uint32_t* result) {
  char* end;
  if (*text < '0' || *text > '9') return false;
  errno = 0;
  const uint64_t value = strtoull(text, &end, 10);
  if (errno || *end || value > max) return false;
  *result = static_cast<uint32_t>(value);
  return true;
}
static bool ParseState(const char* text, uint32_t* result) {
  if (strcmp(text, "pressed") == 0) {
    *result = 1;
    return true;
  }
  if (strcmp(text, "released") == 0) {
    *result = 0;
    return true;
  }
  return false;
}
void Client::HandleCommand(const char* line) {
  char operation[16];
  char first_argument[64];
  char second_argument[64];
  char extra;
  const int matched_fields = sscanf(line, "%15s %63s %63s %c", operation,
                                    first_argument, second_argument, &extra);
  if (matched_fields <= 0) return;
  if (matched_fields == 1 && strcmp(operation, "quit") == 0) {
    done_ = true;
    return;
  }
  if (!ready_) {
    ReportError("not_ready");
    return;
  }
  if (matched_fields != 3) {
    ReportError("invalid_command");
    return;
  }
  wl_fixed_t x;
  wl_fixed_t y;
  uint32_t code;
  uint32_t value;
  if (strcmp(operation, "move") == 0 && ParseFixed(first_argument, &x) &&
      ParseFixed(second_argument, &y)) {
    gxde_ai_input_use_session_v1_move(session_, x, y);
  } else if (strcmp(operation, "scroll") == 0 &&
             ParseFixed(second_argument, &y) &&
             (strcmp(first_argument, "vertical") == 0 ||
              strcmp(first_argument, "horizontal") == 0)) {
    gxde_ai_input_use_session_v1_scroll(
        session_, strcmp(first_argument, "horizontal") == 0, y);
  } else if (strcmp(operation, "button") == 0 &&
             ParseCode(first_argument, 0x117, &code) && code >= 0x110 &&
             ParseState(second_argument, &value)) {
    gxde_ai_input_use_session_v1_button(session_, code, value);
  } else if (strcmp(operation, "key") == 0 &&
             ParseCode(first_argument, 0x2ff, &code) && code > 0 &&
             ParseState(second_argument, &value)) {
    // KEY_MAX is 0x2ff; the compositor also validates its active seat/keymap.
    gxde_ai_input_use_session_v1_key(session_, code, value);
  } else {
    ReportError("invalid_command");
    return;
  }
  printf("{\"event\":\"sent\",\"command\":\"%s\"}\n", operation);
}

int Client::Run() {
  const int64_t deadline = MonotonicMilliseconds() + 90000;
  while (!done_ && !interrupted) {
    while (wl_display_prepare_read(display_) != 0) {
      if (wl_display_dispatch_pending(display_) < 0) return 1;
    }
    if (done_) {
      wl_display_cancel_read(display_);
      break;
    }
    const int flushed = wl_display_flush(display_);
    const bool blocked = flushed < 0 && errno == EAGAIN;
    if (flushed < 0 && !blocked) {
      wl_display_cancel_read(display_);
      return 1;
    }
    pollfd fds[] = {{wl_display_get_fd(display_),
                     static_cast<int16_t>(POLLIN | (blocked ? POLLOUT : 0)), 0},
                    {STDIN_FILENO, POLLIN, 0}};
    int timeout = -1;
    if (!ready_) {
      const int64_t remaining = deadline - MonotonicMilliseconds();
      if (remaining <= 0) {
        wl_display_cancel_read(display_);
        ReportError("approval_wait_timeout");
        return 3;
      }
      timeout = static_cast<int>(remaining);
    }
    const int result = poll(fds, 2, timeout);
    if (result < 0) {
      wl_display_cancel_read(display_);
      if (errno == EINTR) continue;
      return 1;
    }
    if (fds[0].revents & POLLIN) {
      if (wl_display_read_events(display_) < 0) return 1;
    } else {
      wl_display_cancel_read(display_);
    }
    if (wl_display_dispatch_pending(display_) < 0) return 1;
    if (done_) break;
    if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) return 1;
    if ((fds[1].revents & (POLLIN | POLLHUP)) && !ReadCommands()) {
      return 1;
    }
    if (fds[1].revents & (POLLERR | POLLNVAL)) return 1;
  }
  return interrupted != 0 ? 128 + interrupted : status_;
}
bool Client::ReadCommands() {
  char buffer[256];
  const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
  if (count == 0) {
    done_ = true;
    return true;
  }
  if (count < 0) return errno == EINTR;
  for (ssize_t i = 0; i < count && !done_; ++i) {
    if (buffer[i] == '\n') {
      if (command_overflow_) {
        ReportError("command_too_long");
      } else {
        HandleCommand(command_line_.c_str());
      }
      command_line_.clear();
      command_overflow_ = false;
    } else if (command_line_.size() < 255) {
      command_line_ += buffer[i];
    } else {
      command_overflow_ = true;
    }
  }
  return true;
}

int Client::Execute(bool probe) {
  display_ = wl_display_connect(nullptr);
  if (display_ == nullptr) {
    ReportError("wayland_connect_failed");
    return 1;
  }
  registry_ = wl_display_get_registry(display_);
  wl_registry_add_listener(registry_, &kRegistryListener, this);
  if (wl_display_roundtrip(display_) < 0) {
    ReportError("registry_failed");
    return 1;
  }
  if (probe) {
    printf("{\"event\":\"probe\",\"available\":%s,\"version\":%u}\n",
           registry_name_ != 0 ? "true" : "false", version_);
    return 0;
  }
  if (registry_name_ == 0) {
    ReportError("protocol_unavailable");
    return 1;
  }
  manager_ = static_cast<gxde_ai_input_use_manager_v1*>(wl_registry_bind(
      registry_, registry_name_, &gxde_ai_input_use_manager_v1_interface, 1));
  session_ = gxde_ai_input_use_manager_v1_create_session(manager_);
  gxde_ai_input_use_session_v1_add_listener(session_, &kSessionListener, this);
  puts("{\"event\":\"awaiting_approval\"}");
  const int status = Run();
  if (status == 1) ReportError("wayland_disconnected_or_protocol_error");
  return status;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2 ||
      (strcmp(argv[1], "--probe") != 0 && strcmp(argv[1], "--connect") != 0))
    return 2;
  setvbuf(stdout, nullptr, _IOLBF, 0);
  signal(SIGINT, HandleSignal);
  signal(SIGTERM, HandleSignal);
  signal(SIGPIPE, SIG_IGN);
  Client client;
  return client.Execute(strcmp(argv[1], "--probe") == 0);
}
