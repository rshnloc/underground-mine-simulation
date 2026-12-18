#include "server.hpp"
#include "simulation.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

namespace {
std::atomic<bool> g_stop{false};

void signal_handler(int) {
    g_stop.store(true);
}

std::string resolve_data_dir(const std::string& arg_dir) {
    if (!arg_dir.empty()) return arg_dir;
    if (std::filesystem::exists("data/block_model.csv")) return "data";
    if (std::filesystem::exists("../data/block_model.csv")) return "../data";
    return "data";
}
} // namespace

int main(int argc, char** argv) {
    std::string data_dir_arg;
    std::string export_dir_arg;
    std::string fail_equip_id;
    int port = 8080;
    bool headless = false;
    int ticks = 120;
    double dt = 5.0;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--data-dir" && i + 1 < argc) data_dir_arg = argv[++i];
        else if (a == "--export-dir" && i + 1 < argc) export_dir_arg = argv[++i];
        else if (a == "--fail-equip" && i + 1 < argc) fail_equip_id = argv[++i];
        else if (a == "--port" && i + 1 < argc) port = std::stoi(argv[++i]);
        else if (a == "--ticks" && i + 1 < argc) ticks = std::stoi(argv[++i]);
        else if (a == "--dt" && i + 1 < argc) dt = std::stod(argv[++i]);
        else if (a == "--headless") headless = true;
    }

    std::string data_dir = resolve_data_dir(data_dir_arg);
    mine::SimulationEngine engine;
    if (!engine.initialize(data_dir)) {
        std::cerr << "Failed to initialize simulation from data dir: " << data_dir << "\n";
        return 1;
    }

    if (headless) {
        int half = ticks / 2;
        for (int t = 0; t < ticks; ++t) {
            if (!fail_equip_id.empty() && t == half) {
                mine::JsonValue cmd = mine::JsonValue::object();
                cmd["action"] = "fail_equipment";
                cmd["id"] = fail_equip_id;
                cmd["reason"] = "Headless test fault";
                engine.handle_command(cmd);
            }
            engine.step(dt);
        }
        if (!export_dir_arg.empty()) {
            engine.write_export_files(export_dir_arg);
        }
        std::cout << engine.state_snapshot_json().dump() << "\n";
        return 0;
    }

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    mine::MineServer server(engine, port);
    if (!server.start()) {
        std::cerr << "Failed to bind HTTP/WebSocket server on port " << port << "\n";
        return 1;
    }

    std::cout << "Underground Mine Simulation Engine running on http://localhost:" << port
              << " (WebSocket: ws://localhost:" << port << "/ws)\n";
    std::cout << "Loaded data from: " << std::filesystem::absolute(data_dir).string() << std::endl;

    while (!g_stop.load()) {
        if (engine.is_running()) {
            double spd = engine.speed();
            engine.step(2.5 * spd);
            server.broadcast_state();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    std::cout << "Shutting down Mine Simulation Engine...\n";
    server.stop();
    return 0;
}
