#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace pt { class VirtualPads; }
namespace pt::uwp {
// Opt-in for this session. Pump and all SDL operations run on the game thread.
class DsuClient {
public:
    DsuClient();
    ~DsuClient();
    DsuClient(const DsuClient&) = delete;
    DsuClient& operator=(const DsuClient&) = delete;
    bool Connect(const std::array<int, 4>& address, int port, int pad);
    void Disconnect(pt::VirtualPads& pads);
    void Pump(pt::VirtualPads& pads);
    const char* Status() const;
    bool Enabled() const;
    bool StartSearch();
    bool Searching() const;
    const std::vector<std::array<int, 4>>& FoundServers() const;
    const char* SearchStatus() const;
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
