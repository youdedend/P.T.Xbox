#pragma once

// Cemuhook DSU protocol v1001. Parsing is independent of sockets and SDL so
// untrusted datagrams can be validated and tested on a host without an Xbox.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>

namespace pt::dsu {
constexpr uint16_t kVersion = 1001;
constexpr size_t kDataSize = 100;

inline uint16_t Read16(const uint8_t* p) { return uint16_t(p[0]) | uint16_t(p[1]) << 8; }
inline uint32_t Read32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline void Put16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void Put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}
inline uint32_t Crc32(std::span<const uint8_t> bytes) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < bytes.size(); ++i) {
        crc ^= (i >= 8 && i < 12) ? 0 : bytes[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
inline std::array<uint8_t, 28> RegisterAll(uint32_t client_id) {
    std::array<uint8_t, 28> packet{};
    packet[0] = 'D'; packet[1] = 'S'; packet[2] = 'U'; packet[3] = 'C';
    Put16(packet.data() + 4, kVersion);
    Put16(packet.data() + 6, 12);
    Put32(packet.data() + 12, client_id);
    Put32(packet.data() + 16, 0x100002);
    Put32(packet.data() + 8, Crc32(packet));
    return packet;
}
inline std::array<uint8_t, 20> VersionRequest(uint32_t client_id) {
    std::array<uint8_t, 20> packet{};
    packet[0] = 'D'; packet[1] = 'S'; packet[2] = 'U'; packet[3] = 'C';
    Put16(packet.data() + 4, kVersion); Put16(packet.data() + 6, 4);
    Put32(packet.data() + 12, client_id); Put32(packet.data() + 16, 0x100000);
    Put32(packet.data() + 8, Crc32(packet));
    return packet;
}
inline bool IsVersionResponse(std::span<const uint8_t> p) {
    return (p.size() == 22 || p.size() == 24) && p[0] == 'D' && p[1] == 'S' && p[2] == 'U' && p[3] == 'S' &&
        Read16(p.data() + 4) == kVersion && Read16(p.data() + 6) == p.size() - 16 &&
        Read32(p.data() + 16) == 0x100000 && Read32(p.data() + 8) == Crc32(p) && Read16(p.data() + 20) >= kVersion;
}
struct PadState {
    uint8_t index = 0;
    bool connected = false;
    uint32_t sequence = 0;
    uint8_t buttons1 = 0, buttons2 = 0, ps = 0, touch_button = 0;
    uint8_t lx = 128, ly = 128, rx = 128, ry = 128;
    uint8_t l2 = 0, r2 = 0;
    bool touch_active = false;
    uint16_t touch_x = 0, touch_y = 0;
    std::array<float, 3> gyro_rad{};
};
inline bool ParseData(std::span<const uint8_t> p, PadState& out) {
    if (p.size() != kDataSize || p[0] != 'D' || p[1] != 'S' || p[2] != 'U' || p[3] != 'S' ||
        Read16(p.data() + 4) != kVersion || Read16(p.data() + 6) != p.size() - 16 ||
        Read32(p.data() + 16) != 0x100002 || Read32(p.data() + 8) != Crc32(p) || p[20] >= 4) return false;
    PadState s;
    s.index = p[20]; s.connected = p[21] == 2; s.sequence = Read32(p.data() + 32);
    s.buttons1 = p[36]; s.buttons2 = p[37]; s.ps = p[38]; s.touch_button = p[39];
    s.lx = p[40]; s.ly = p[41]; s.rx = p[42]; s.ry = p[43];
    s.r2 = p[54]; s.l2 = p[55];
    s.touch_active = p[56] != 0; s.touch_x = Read16(p.data() + 58); s.touch_y = Read16(p.data() + 60);
    for (size_t i = 0; i < 3; ++i) {
        const float degrees = std::bit_cast<float>(Read32(p.data() + 88 + 4 * i));
        if (!std::isfinite(degrees) || std::abs(degrees) > 10000.0f) return false;
        s.gyro_rad[i] = degrees * 0.01745329252f;
    }
    out = s;
    return true;
}
}
