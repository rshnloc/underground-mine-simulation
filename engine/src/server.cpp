#include "server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <iostream>
#include <sstream>
#include <thread>

namespace mine {

namespace {

inline uint32_t rotl32(uint32_t v, int bits) {
    return (v << bits) | (v >> (32 - bits));
}

std::array<uint8_t, 20> sha1_digest(const std::string& input) {
    uint64_t bit_len = static_cast<uint64_t>(input.size()) * 8ULL;
    std::vector<uint8_t> data(input.begin(), input.end());
    data.push_back(0x80);
    while ((data.size() % 64) != 56) data.push_back(0x00);
    for (int i = 7; i >= 0; --i) {
        data.push_back(static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFF));
    }

    uint32_t h0 = 0x67452301;
    uint32_t h1 = 0xEFCDAB89;
    uint32_t h2 = 0x98BADCFE;
    uint32_t h3 = 0x10325476;
    uint32_t h4 = 0xC3D2E1F0;

    for (size_t offset = 0; offset < data.size(); offset += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(data[offset + i * 4]) << 24) |
                   (static_cast<uint32_t>(data[offset + i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(data[offset + i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(data[offset + i * 4 + 3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f = 0, k = 0;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = temp;
        }
        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    std::array<uint8_t, 20> out{};
    uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        out[i * 4] = static_cast<uint8_t>((hs[i] >> 24) & 0xFF);
        out[i * 4 + 1] = static_cast<uint8_t>((hs[i] >> 16) & 0xFF);
        out[i * 4 + 2] = static_cast<uint8_t>((hs[i] >> 8) & 0xFF);
        out[i * 4 + 3] = static_cast<uint8_t>(hs[i] & 0xFF);
    }
    return out;
}

std::string base64_encode(const uint8_t* data, size_t len) {
    static const char* kTab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t b = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) b |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < len) b |= static_cast<uint32_t>(data[i + 2]);
        out.push_back(kTab[(b >> 18) & 0x3F]);
        out.push_back(kTab[(b >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? kTab[(b >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? kTab[b & 0x3F] : '=');
    }
    return out;
}

std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool recv_exact(int fd, uint8_t* buf, size_t len) {
    size_t got = 0;
    while (got < len) {
        ssize_t r = ::recv(fd, buf + got, len - got, 0);
        if (r <= 0) return false;
        got += static_cast<size_t>(r);
    }
    return true;
}

} // namespace

MineServer::MineServer(SimulationEngine& engine, int port) : engine_(engine), port_(port) {}

MineServer::~MineServer() {
    stop();
}

std::string MineServer::compute_ws_accept(const std::string& key) {
    const std::string guid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    auto digest = sha1_digest(trim(key) + guid);
    return base64_encode(digest.data(), digest.size());
}

bool MineServer::send_all(int fd, const void* data, size_t len) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    size_t sent = 0;
    while (sent < len) {
        ssize_t w = ::send(fd, p + sent, len - sent, 0);
        if (w <= 0) return false;
        sent += static_cast<size_t>(w);
    }
    return true;
}

void MineServer::send_http_response(int fd, int status, const std::string& status_text,
                                    const std::string& content_type, const std::string& body) {
    std::ostringstream hdr;
    hdr << "HTTP/1.1 " << status << ' ' << status_text << "\r\n"
        << "Content-Type: " << content_type << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Access-Control-Allow-Origin: *\r\n"
        << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        << "Access-Control-Allow-Headers: Content-Type\r\n"
        << "Connection: close\r\n\r\n";
    std::string h = hdr.str();
    send_all(fd, h.data(), h.size());
    if (!body.empty()) send_all(fd, body.data(), body.size());
}

bool MineServer::send_ws_frame(const std::shared_ptr<WsClient>& client, uint8_t opcode, const std::string& payload) {
    if (!client || !client->alive.load()) return false;
    std::lock_guard<std::mutex> lock(client->write_mtx);
    if (!client->alive.load()) return false;

    std::vector<uint8_t> frame;
    frame.reserve(payload.size() + 10);
    frame.push_back(static_cast<uint8_t>(0x80 | (opcode & 0x0F)));

    size_t len = payload.size();
    if (len <= 125) {
        frame.push_back(static_cast<uint8_t>(len));
    } else if (len <= 65535) {
        frame.push_back(126);
        frame.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        frame.push_back(static_cast<uint8_t>(len & 0xFF));
    } else {
        frame.push_back(127);
        for (int i = 7; i >= 0; --i) {
            frame.push_back(static_cast<uint8_t>((static_cast<uint64_t>(len) >> (i * 8)) & 0xFF));
        }
    }
    frame.insert(frame.end(), payload.begin(), payload.end());
    if (!send_all(client->fd, frame.data(), frame.size())) {
        client->alive.store(false);
        return false;
    }
    return true;
}

void MineServer::remove_dead_clients() {
    std::lock_guard<std::mutex> lock(clients_mtx_);
    clients_.erase(
        std::remove_if(clients_.begin(), clients_.end(), [](const std::shared_ptr<WsClient>& c) {
            return !c || !c->alive.load();
        }),
        clients_.end());
}

void MineServer::broadcast_state() {
    std::vector<std::shared_ptr<WsClient>> snapshot_clients;
    {
        std::lock_guard<std::mutex> lock(clients_mtx_);
        snapshot_clients = clients_;
    }
    if (snapshot_clients.empty()) return;

    std::string payload = engine_.state_snapshot_json().dump();
    bool any_dead = false;
    for (const auto& c : snapshot_clients) {
        if (!send_ws_frame(c, 0x1, payload)) any_dead = true;
    }
    if (any_dead) remove_dead_clients();
}

void MineServer::run_ws_client(const std::shared_ptr<WsClient>& client) {
    // Push immediate state upon WebSocket connection
    send_ws_frame(client, 0x1, engine_.state_snapshot_json().dump());

    while (running_.load() && client->alive.load()) {
        uint8_t hdr[2];
        if (!recv_exact(client->fd, hdr, 2)) break;

        uint8_t opcode = hdr[0] & 0x0F;
        bool masked = (hdr[1] & 0x80) != 0;
        uint64_t len = hdr[1] & 0x7F;

        if (len == 126) {
            uint8_t ext[2];
            if (!recv_exact(client->fd, ext, 2)) break;
            len = (static_cast<uint64_t>(ext[0]) << 8) | ext[1];
        } else if (len == 127) {
            uint8_t ext[8];
            if (!recv_exact(client->fd, ext, 8)) break;
            len = 0;
            for (int i = 0; i < 8; ++i) len = (len << 8) | ext[i];
        }

        if (len > 4 * 1024 * 1024) break; // guard huge frames

        uint8_t mask[4] = {0, 0, 0, 0};
        if (masked && !recv_exact(client->fd, mask, 4)) break;

        std::string payload(static_cast<size_t>(len), '\0');
        if (len > 0) {
            if (!recv_exact(client->fd, reinterpret_cast<uint8_t*>(payload.data()), static_cast<size_t>(len))) {
                break;
            }
            if (masked) {
                for (size_t i = 0; i < payload.size(); ++i) {
                    payload[i] = static_cast<char>(static_cast<uint8_t>(payload[i]) ^ mask[i % 4]);
                }
            }
        }

        if (opcode == 0x8) {
            send_ws_frame(client, 0x8, "");
            break;
        } else if (opcode == 0x9) {
            send_ws_frame(client, 0xA, payload);
        } else if (opcode == 0x1) {
            try {
                JsonValue cmd = JsonValue::parse(payload);
                JsonValue ack = engine_.handle_command(cmd);
                ack["type"] = "ack";
                send_ws_frame(client, 0x1, ack.dump());
                broadcast_state();
            } catch (const std::exception& ex) {
                JsonValue err = JsonValue::object();
                err["type"] = "error";
                err["message"] = ex.what();
                send_ws_frame(client, 0x1, err.dump());
            }
        }
    }

    client->alive.store(false);
    ::close(client->fd);
    remove_dead_clients();
}

void MineServer::handle_connection(int client_fd) {
    std::string req;
    char buf[4096];
    size_t hdr_end = std::string::npos;

    while ((hdr_end = req.find("\r\n\r\n")) == std::string::npos) {
        ssize_t r = ::recv(client_fd, buf, sizeof(buf), 0);
        if (r <= 0) {
            ::close(client_fd);
            return;
        }
        req.append(buf, static_cast<size_t>(r));
        if (req.size() > 65536) {
            ::close(client_fd);
            return;
        }
    }

    std::string header_part = req.substr(0, hdr_end);
    std::string body = req.substr(hdr_end + 4);

    std::istringstream iss(header_part);
    std::string method, path, version;
    iss >> method >> path >> version;

    std::unordered_map<std::string, std::string> headers;
    std::string line;
    std::getline(iss, line);
    while (std::getline(iss, line)) {
        auto colon = line.find(':');
        if (colon != std::string::npos) {
            headers[to_lower(trim(line.substr(0, colon)))] = trim(line.substr(colon + 1));
        }
    }

    // Read remaining Content-Length body if POST
    size_t content_len = 0;
    if (headers.count("content-length")) {
        content_len = static_cast<size_t>(std::stoul(headers["content-length"]));
    }
    while (body.size() < content_len && content_len <= 4 * 1024 * 1024) {
        ssize_t r = ::recv(client_fd, buf, sizeof(buf), 0);
        if (r <= 0) break;
        body.append(buf, static_cast<size_t>(r));
    }

    // Strip query string from path
    auto qpos = path.find('?');
    std::string route = (qpos == std::string::npos) ? path : path.substr(0, qpos);

    if (method == "OPTIONS") {
        send_http_response(client_fd, 204, "No Content", "text/plain", "");
        ::close(client_fd);
        return;
    }

    // Check WebSocket upgrade
    if (headers.count("upgrade") && to_lower(headers["upgrade"]) == "websocket" &&
        headers.count("sec-websocket-key")) {
        std::string accept = compute_ws_accept(headers["sec-websocket-key"]);
        std::ostringstream hs;
        hs << "HTTP/1.1 101 Switching Protocols\r\n"
           << "Upgrade: websocket\r\n"
           << "Connection: Upgrade\r\n"
           << "Sec-WebSocket-Accept: " << accept << "\r\n\r\n";
        std::string hs_str = hs.str();
        if (!send_all(client_fd, hs_str.data(), hs_str.size())) {
            ::close(client_fd);
            return;
        }
        auto client = std::make_shared<WsClient>();
        client->fd = client_fd;
        {
            std::lock_guard<std::mutex> lock(clients_mtx_);
            clients_.push_back(client);
        }
        run_ws_client(client);
        return;
    }

    // HTTP REST API routes
    if (method == "GET" && route == "/api/health") {
        JsonValue h = JsonValue::object();
        h["status"] = "ok";
        h["running"] = engine_.is_running();
        send_http_response(client_fd, 200, "OK", "application/json", h.dump());
    } else if (method == "GET" && route == "/api/state") {
        send_http_response(client_fd, 200, "OK", "application/json", engine_.state_snapshot_json().dump());
    } else if (method == "GET" && route == "/api/geology/blocks") {
        bool all = (path.find("all=1") != std::string::npos);
        send_http_response(client_fd, 200, "OK", "application/json", engine_.geology_blocks_json(!all).dump());
    } else if (method == "GET" && route == "/api/geology/drillholes") {
        send_http_response(client_fd, 200, "OK", "application/json", engine_.drillholes_json().dump());
    } else if (method == "GET" && route == "/api/export/production.csv") {
        send_http_response(client_fd, 200, "OK", "text/csv", engine_.export_production_csv());
    } else if (method == "GET" && route == "/api/export/ventilation.csv") {
        send_http_response(client_fd, 200, "OK", "text/csv", engine_.export_ventilation_csv());
    } else if (method == "POST" && route == "/api/command") {
        try {
            JsonValue cmd = JsonValue::parse(body);
            JsonValue res = engine_.handle_command(cmd);
            send_http_response(client_fd, 200, "OK", "application/json", res.dump());
            broadcast_state();
        } catch (const std::exception& ex) {
            JsonValue err = JsonValue::object();
            err["ok"] = false;
            err["error"] = ex.what();
            send_http_response(client_fd, 400, "Bad Request", "application/json", err.dump());
        }
    } else {
        JsonValue nf = JsonValue::object();
        nf["error"] = "Not found";
        send_http_response(client_fd, 404, "Not Found", "application/json", nf.dump());
    }

    ::close(client_fd);
}

bool MineServer::start() {
    ::signal(SIGPIPE, SIG_IGN);

    listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ < 0) return false;

    int opt = 1;
    ::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port_));

    if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        ::close(listen_fd_);
        listen_fd_ = -1;
        return false;
    }

    if (::listen(listen_fd_, 32) < 0) {
        ::close(listen_fd_);
        listen_fd_ = -1;
        return false;
    }

    running_.store(true);
    std::thread([this]() {
        while (running_.load()) {
            sockaddr_in caddr{};
            socklen_t clen = sizeof(caddr);
            int cfd = ::accept(listen_fd_, reinterpret_cast<sockaddr*>(&caddr), &clen);
            if (cfd < 0) {
                if (!running_.load()) break;
                continue;
            }
#ifdef SO_NOSIGPIPE
            int set = 1;
            ::setsockopt(cfd, SOL_SOCKET, SO_NOSIGPIPE, &set, sizeof(set));
#endif
            std::thread(&MineServer::handle_connection, this, cfd).detach();
        }
    }).detach();

    return true;
}

void MineServer::stop() {
    if (!running_.exchange(false)) return;
    if (listen_fd_ >= 0) {
        ::shutdown(listen_fd_, SHUT_RDWR);
        ::close(listen_fd_);
        listen_fd_ = -1;
    }
    std::lock_guard<std::mutex> lock(clients_mtx_);
    for (auto& c : clients_) {
        c->alive.store(false);
        ::shutdown(c->fd, SHUT_RDWR);
        ::close(c->fd);
    }
    clients_.clear();
}

} // namespace mine
