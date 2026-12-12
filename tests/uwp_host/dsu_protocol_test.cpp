#include "engine/platform/dsu_protocol.h"
#include <cstdio>

int main() {
    using namespace pt::dsu;
    bool ok = true;
    const auto request = RegisterAll(0x12345678);
    ok = ok && request[0] == 'D' && request[3] == 'C' && Read16(request.data() + 6) == 12;
    ok = ok && Read32(request.data() + 8) == 0x71643738 && Read32(request.data() + 8) == Crc32(request) && Read32(request.data() + 12) == 0x12345678;
    const auto version = VersionRequest(0x12345678);
    ok = ok && version[3] == 'C' && Read16(version.data() + 6) == 4 && Read32(version.data() + 16) == 0x100000;
    ok = ok && Read32(version.data() + 8) == Crc32(version);
    std::array<uint8_t, 22> answer{};
    answer[0] = 'D'; answer[1] = 'S'; answer[2] = 'U'; answer[3] = 'S';
    Put16(answer.data() + 4, kVersion); Put16(answer.data() + 6, 6); Put32(answer.data() + 16, 0x100000);
    Put16(answer.data() + 20, kVersion); Put32(answer.data() + 8, Crc32(answer));
    ok = ok && IsVersionResponse(answer);
    answer[20] ^= 1; ok = ok && !IsVersionResponse(answer);
    ok = ok && !IsVersionResponse(std::span<const uint8_t>(answer.data(), 20));
    std::array<uint8_t, kDataSize> msg{};
    msg[0]='D'; msg[1]='S'; msg[2]='U'; msg[3]='S';
    Put16(msg.data()+4, kVersion); Put16(msg.data()+6, 84); Put32(msg.data()+16, 0x100002);
    msg[20]=0; msg[21]=2; msg[36]=0x10; msg[37]=0x40; msg[40]=255; msg[54]=100;
    Put32(msg.data()+88, std::bit_cast<uint32_t>(180.0f)); Put32(msg.data()+8, Crc32(msg));
    PadState state;
    ok = ok && ParseData(msg, state) && state.connected && state.buttons1 == 0x10 && state.buttons2 == 0x40;
    ok = ok && state.lx == 255 && state.r2 == 100 && std::abs(state.gyro_rad[0] - 3.14159265f) < 0.0001f;
    msg[40] ^= 1; ok = ok && !ParseData(msg, state);
    ok = ok && !ParseData(std::span<const uint8_t>(msg.data(), 24), state);
    msg[40] ^= 1; msg[20] = 4; Put32(msg.data()+8, Crc32(msg)); ok = ok && !ParseData(msg, state);
    msg[20] = 0; Put32(msg.data()+88, 0x7fc00000); Put32(msg.data()+8, Crc32(msg));
    ok = ok && !ParseData(msg, state); // non-finite motion is never sent to SDL
    Put32(msg.data()+88, 0); Put16(msg.data()+6, 83); Put32(msg.data()+8, Crc32(msg));
    ok = ok && !ParseData(msg, state); // internally inconsistent packet length
    std::puts(ok ? "DSU protocol: PASS" : "DSU protocol: FAIL");
    return ok ? 0 : 1;
}
