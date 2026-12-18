#pragma once
#include <atomic>
#include <cstdint>
#include <string>

#ifdef __SWITCH__
#include <switch.h>
#else
#include <thread>
#endif

namespace sc {

struct LanServerStatus {
    bool running = false;
    std::string url;
    std::string ip = "0.0.0.0";
    uint16_t port = 0;
    uint64_t requests_served = 0;
    std::string last_error;
};

class LanServer {
  public:
    LanServer() = default;
    ~LanServer();
    LanServer(const LanServer &) = delete;
    LanServer &operator=(const LanServer &) = delete;

    bool start(const std::string &sd_root, const std::string &runtime_root,
               const std::string &bind_ip = "0.0.0.0", uint16_t port = 8080,
               std::string *error = nullptr);
    void stop();

    bool is_running() const { return running_.load(); }
    uint16_t bound_port() const { return port_.load(); }
    uint64_t requests_served() const { return requests_.load(); }
    LanServerStatus status() const;

  private:
    void serve_loop();
    void handle_client(int client_fd);

    std::string sd_root_;
    std::string runtime_root_;
    std::string advertised_ip_ = "127.0.0.1";
    std::string last_error_;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
    std::atomic<uint16_t> port_{0};
    std::atomic<uint64_t> requests_{0};
    int listen_fd_ = -1;
    bool joinable_ = false;
#ifdef __SWITCH__
    Thread thread_{};
    static void thread_entry(void *ctx);
#else
    std::thread thread_;
#endif
};

} // namespace sc
