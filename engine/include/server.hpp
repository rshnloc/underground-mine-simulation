#pragma once

#include "simulation.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace mine {

class MineServer {
public:
    MineServer(SimulationEngine& engine, int port);
    ~MineServer();

    bool start();
    void stop();
    void broadcast_state();

private:
    struct WsClient {
        int fd = -1;
        std::mutex write_mtx;
        std::atomic<bool> alive{true};
    };

    SimulationEngine& engine_;
    int port_;
    int listen_fd_ = -1;
    std::atomic<bool> running_{false};

    std::mutex clients_mtx_;
    std::vector<std::shared_ptr<WsClient>> clients_;

    void handle_connection(int client_fd);
    void run_ws_client(const std::shared_ptr<WsClient>& client);
    void remove_dead_clients();

    static bool send_all(int fd, const void* data, size_t len);
    static bool send_ws_frame(const std::shared_ptr<WsClient>& client, uint8_t opcode, const std::string& payload);
    static void send_http_response(int fd, int status, const std::string& status_text,
                                   const std::string& content_type, const std::string& body);
    static std::string compute_ws_accept(const std::string& key);
};

} // namespace mine
