#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "uwp_platform.h"

namespace pt::uwp {

namespace {

constexpr uint16_t kFirstPort = 9000;
constexpr uint16_t kLastPort = 9009;
constexpr size_t kMaxHistoryLines = 256;

struct NetLogState {
    std::mutex mu;
    std::vector<SOCKET> clients;
    std::deque<std::string> history;
    SOCKET listen_sock = INVALID_SOCKET;
    std::atomic<bool> running{false};
    std::atomic<uint16_t> bound_port{0};
    std::thread accept_thread;
    bool wsa_started = false;
};

NetLogState& State() {
    static NetLogState s;
    return s;
}

bool SendAll(SOCKET s, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        const int chunk = static_cast<int>(std::min<size_t>(len - sent, 65536));
        const int rc = ::send(s, data + sent, chunk, 0);
        if (rc <= 0) {
            return false;
        }
        sent += static_cast<size_t>(rc);
    }
    return true;
}

} // namespace

bool StartNetLogServer(uint16_t* out_bound_port) {
    NetLogState& st = State();
    if (st.running.load(std::memory_order_acquire)) {
        if (out_bound_port) *out_bound_port = st.bound_port.load(std::memory_order_relaxed);
        return true;
    }

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return false;
    }

    SOCKET ls = INVALID_SOCKET;
    uint16_t chosen_port = 0;
    for (uint16_t port = kFirstPort; port <= kLastPort; ++port) {
        SOCKET cand = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (cand == INVALID_SOCKET) continue;

        BOOL reuse = FALSE;
        ::setsockopt(cand, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);

        if (::bind(cand, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0 &&
            ::listen(cand, SOMAXCONN) == 0) {
            ls = cand;
            chosen_port = port;
            break;
        }
        ::closesocket(cand);
    }

    if (ls == INVALID_SOCKET) {
        WSACleanup();
        return false;
    }

    {
        std::lock_guard<std::mutex> lk(st.mu);
        st.wsa_started = true;
        st.listen_sock = ls;
        st.bound_port.store(chosen_port, std::memory_order_release);
        st.running.store(true, std::memory_order_release);
    }

    st.accept_thread = std::thread([&st]() {
        while (st.running.load(std::memory_order_acquire)) {
            SOCKET ls_snap = st.listen_sock;
            if (ls_snap == INVALID_SOCKET) break;

            fd_set read_set;
            FD_ZERO(&read_set);
            FD_SET(ls_snap, &read_set);
            timeval tv{0, 250000};
            const int sel = ::select(0, &read_set, nullptr, nullptr, &tv);
            if (sel <= 0) continue;

            sockaddr_in peer{};
            int peer_len = sizeof(peer);
            SOCKET client = ::accept(ls_snap, reinterpret_cast<sockaddr*>(&peer), &peer_len);
            if (client == INVALID_SOCKET) continue;

            DWORD snd_timeout_ms = 250;
            ::setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&snd_timeout_ms),
                         sizeof(snd_timeout_ms));

            std::lock_guard<std::mutex> lk(st.mu);
            if (!st.running.load(std::memory_order_relaxed)) {
                ::closesocket(client);
                break;
            }
            bool ok = true;
            for (const std::string& past : st.history) {
                if (!SendAll(client, past.data(), past.size())) {
                    ok = false;
                    break;
                }
            }
            if (ok) {
                st.clients.push_back(client);
            } else {
                ::closesocket(client);
            }
        }
    });

    if (out_bound_port) *out_bound_port = chosen_port;
    return true;
}

void StopNetLogServer() {
    NetLogState& st = State();
    if (!st.running.exchange(false, std::memory_order_acq_rel)) {
        return;
    }

    SOCKET ls = INVALID_SOCKET;
    std::vector<SOCKET> clients;
    bool wsa = false;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        ls = st.listen_sock;
        st.listen_sock = INVALID_SOCKET;
        clients.swap(st.clients);
        wsa = st.wsa_started;
        st.wsa_started = false;
        st.bound_port.store(0, std::memory_order_release);
    }

    if (ls != INVALID_SOCKET) {
        ::closesocket(ls);
    }
    for (SOCKET c : clients) {
        ::shutdown(c, SD_BOTH);
        ::closesocket(c);
    }
    if (st.accept_thread.joinable()) {
        st.accept_thread.join();
    }
    if (wsa) {
        WSACleanup();
    }
}

uint16_t NetLogBoundPort() {
    return State().bound_port.load(std::memory_order_acquire);
}

void BroadcastNetLog(std::string_view line) {
    if (line.empty()) return;
    NetLogState& st = State();

    std::string formatted;
    formatted.reserve(line.size() + 2);
    formatted.append(line);
    if (formatted.back() != '\n') {
        formatted.push_back('\n');
    }

    std::lock_guard<std::mutex> lk(st.mu);
    if (st.history.size() >= kMaxHistoryLines) {
        st.history.pop_front();
    }
    st.history.push_back(formatted);

    if (!st.running.load(std::memory_order_relaxed) || st.clients.empty()) {
        return;
    }

    for (auto it = st.clients.begin(); it != st.clients.end();) {
        if (!SendAll(*it, formatted.data(), formatted.size())) {
            ::closesocket(*it);
            it = st.clients.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace pt::uwp
