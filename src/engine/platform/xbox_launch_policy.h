#pragma once

namespace pt::xbox {
// Auto-start remains opt-in and never bypasses a recovery session, the first
// launcher frame, user interaction, a pending scan or missing game data.
constexpr bool AutoStartReady(bool armed, bool safe_mode, bool first_frame_presented, bool assets_ready,
                              bool scan_pending, bool cancelled, bool countdown_elapsed) {
    return armed && !safe_mode && first_frame_presented && assets_ready && !scan_pending && !cancelled && countdown_elapsed;
}
}
