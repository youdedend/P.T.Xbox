#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include "uwp_dsu.h"
#include "engine/platform/dsu_protocol.h"
#include "engine/platform/virtual_pad.h"

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace pt::uwp {
namespace {
using Clock = std::chrono::steady_clock;
constexpr int kVirtualSlot = 0;
float Stick(uint8_t n) { return n >= 128 ? (n - 128) / 127.0f : (int(n) - 128) / 128.0f; }
void Apply(pt::VirtualPads& pads, const dsu::PadState& s) {
    const auto b = [&](const char* name, bool v) { pads.SetButton(kVirtualSlot, name, v); };
    b("share", s.buttons1 & 1); b("l3", s.buttons1 & 2); b("r3", s.buttons1 & 4);
    b("options", s.buttons1 & 8); b("up", s.buttons1 & 16); b("right", s.buttons1 & 32);
    b("down", s.buttons1 & 64); b("left", s.buttons1 & 128);
    b("l1", s.buttons2 & 4); b("r1", s.buttons2 & 8); b("triangle", s.buttons2 & 16);
    b("circle", s.buttons2 & 32); b("cross", s.buttons2 & 64); b("square", s.buttons2 & 128);
    b("guide", s.ps != 0); b("touchpad", s.touch_button != 0);
    pads.SetAxis(kVirtualSlot, "lx", Stick(s.lx)); pads.SetAxis(kVirtualSlot, "ly", Stick(s.ly));
    pads.SetAxis(kVirtualSlot, "rx", Stick(s.rx)); pads.SetAxis(kVirtualSlot, "ry", Stick(s.ry));
    pads.SetAxis(kVirtualSlot, "l2", s.l2 / 255.0f); pads.SetAxis(kVirtualSlot, "r2", s.r2 / 255.0f);
    pads.SetTouch(kVirtualSlot, s.touch_active, std::min(s.touch_x / 1919.0f, 1.0f), std::min(s.touch_y / 941.0f, 1.0f));
    pads.SetGyro(kVirtualSlot, s.gyro_rad[0], s.gyro_rad[1], s.gyro_rad[2]);
}
}
struct DsuClient::State {
    SOCKET socket = INVALID_SOCKET;
    bool wsa = false;
    int pad = 0;
    bool live = false;
    bool got_sequence = false;
    uint32_t sequence = 0;
    uint32_t client_id = 0;
    Clock::time_point last_data{}, last_request{}, last_pump{};
    const char* status = "Disconnected";
};
DsuClient::DsuClient() : state_(std::make_unique<State>()) {}
DsuClient::~DsuClient() {
    if (state_->socket != INVALID_SOCKET) closesocket(state_->socket);
    if (state_->wsa) WSACleanup();
}
bool DsuClient::Enabled() const { return state_->socket != INVALID_SOCKET; }
const char* DsuClient::Status() const { return state_->status; }
bool DsuClient::Connect(const std::array<int, 4>& address, int port, int pad) {
    if (Enabled() || port < 1 || port > 65535 || pad < 0 || pad > 3) return false;
    for (int v : address) if (v < 0 || v > 255) return false;
    // Exclude unspecified, broadcast, and multicast endpoints.
    if (address[0] == 0 || address[0] >= 224 || address[0] == 127 || address[3] == 255) {
        state_->status = "Invalid server address"; return false;
    }
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) { state_->status = "Winsock startup failed"; return false; }
    state_->wsa = true;
    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) { WSACleanup(); state_->wsa = false; state_->status = "Socket failed"; return false; }
    u_long nonblocking = 1;
    sockaddr_in peer{};
    peer.sin_family = AF_INET; peer.sin_port = htons(static_cast<u_short>(port));
    const uint32_t ip = (uint32_t(address[0]) << 24) | (uint32_t(address[1]) << 16) | (uint32_t(address[2]) << 8) | uint32_t(address[3]);
    peer.sin_addr.s_addr = htonl(ip);
    if (ioctlsocket(sock, FIONBIO, &nonblocking) != 0 || connect(sock, reinterpret_cast<sockaddr*>(&peer), sizeof(peer)) != 0) {
        closesocket(sock); WSACleanup(); state_->wsa = false; state_->status = "Socket setup failed"; return false;
    }
    state_->socket = sock; state_->pad = pad; state_->live = false; state_->got_sequence = false;
    state_->last_request = {}; state_->last_data = {}; state_->last_pump = {};
    state_->client_id = static_cast<uint32_t>(Clock::now().time_since_epoch().count());
    state_->status = "Waiting for server";
    return true;
}
void DsuClient::Disconnect(pt::VirtualPads& pads) {
    if (state_->socket != INVALID_SOCKET) closesocket(state_->socket);
    if (state_->wsa) WSACleanup();
    state_->socket = INVALID_SOCKET; state_->wsa = false; state_->live = false; state_->got_sequence = false;
    if (pads.Attached(kVirtualSlot)) pads.Detach(kVirtualSlot);
    state_->status = "Disconnected";
}
void DsuClient::Pump(pt::VirtualPads& pads) {
    if (!Enabled()) return;
    const auto now = Clock::now();
    const float dt = state_->last_pump.time_since_epoch().count() == 0 ? 0.0f :
        std::chrono::duration<float>(now - state_->last_pump).count();
    state_->last_pump = now;
    if (state_->last_request.time_since_epoch().count() == 0 || now - state_->last_request >= std::chrono::seconds(1)) {
        const auto request = dsu::RegisterAll(state_->client_id);
        send(state_->socket, reinterpret_cast<const char*>(request.data()), static_cast<int>(request.size()), 0);
        state_->last_request = now;
    }
    // Connected UDP restricts responses to the configured endpoint. Cap work per frame.
    for (int i = 0; i < 32; ++i) {
        std::array<uint8_t, 512> bytes{};
        const int n = recv(state_->socket, reinterpret_cast<char*>(bytes.data()), static_cast<int>(bytes.size()), 0);
        if (n <= 0) break;
        dsu::PadState pad;
        if (!dsu::ParseData(std::span<const uint8_t>(bytes.data(), static_cast<size_t>(n)), pad) || pad.index != state_->pad) continue;
        if (!pad.connected) {
            if (pads.Attached(kVirtualSlot)) pads.Detach(kVirtualSlot);
            state_->live = false; state_->got_sequence = false; state_->status = "Controller disconnected";
            continue;
        }
        if (state_->got_sequence && static_cast<int32_t>(pad.sequence - state_->sequence) <= 0) continue;
        if (!pads.Attached(kVirtualSlot) && !pads.Attach(kVirtualSlot, "ps4")) { state_->status = "Virtual controller unavailable"; continue; }
        state_->sequence = pad.sequence; state_->got_sequence = true; state_->last_data = now;
        state_->live = true; state_->status = "Receiving controller"; Apply(pads, pad);
    }
    if (state_->live && now - state_->last_data > std::chrono::seconds(2)) {
        if (pads.Attached(kVirtualSlot)) pads.Detach(kVirtualSlot);
        state_->live = false; state_->got_sequence = false; state_->status = "Signal lost; retrying";
    }
    if (state_->live) pads.PumpSensors(std::clamp(dt, 0.0f, 0.1f));
}
}
