#include "engine/ui/xbox_concept_layout.h"
#include "engine/ui/xbox_concept_widgets.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <utility>

static bool frame(float h, int selected, bool request_scroll, bool& visible) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(h * 16.0f / 9.0f, h);
    io.DeltaTime = 1.0f / 60.0f;
    const float s = h / 1080.0f;
    const auto layout = pt::ui::XboxConcept(s, io.DisplaySize.x * .9f);
    bool ok = layout.width > 0 && layout.width + 2 * layout.left <= io.DisplaySize.x * .9f &&
              layout.status_y + layout.status_height < 850 * s && layout.option_selected_height > layout.option_height;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("launcher", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::SetCursorPos(ImVec2(layout.left, layout.options_rows_y));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, layout.option_gap));
    ImGui::BeginChild("rows", ImVec2(layout.width + 24*s, 480*s), false);
    for (int i = 0; i < 9; ++i) {
        ImGui::PushID(i);
        int before = ImGui::GetWindowDrawList()->VtxBuffer.Size;
        pt::ui::XboxConceptCard("row", i == 8 ? "DSU controllers" : "A setting", "On",
                                i == selected ? "Selected description" : nullptr, i == selected,
                                layout.width, i == selected ? layout.option_selected_height : layout.option_height,
                                s, ImGui::GetFont());
        if (i == selected) {
            visible = ImGui::IsItemVisible();
            if (visible) ok = ok && ImGui::GetWindowDrawList()->VtxBuffer.Size > before;
            if (request_scroll) ImGui::SetScrollHereY(.5f);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::Render();
    return ok;
}
// Exercise the real font metrics and widget rectangles in the same 5% safe area
// and body/footer geometry used by the launcher, at 720p, 1080p and 4K.
static bool home_frame(float h, int selected, pt::ui::XboxDataStatus status, ImFont* body, ImFont* header) {
    const float s = h / 1080.0f, w = h * 16.0f / 9.0f;
    const float mx = w * .05f, my = h * .05f, content = w - 2*mx;
    const float footer_y = h - my - 62*s, body_y = my + 62*s;
    const float body_h = footer_y - body_y - 12*s;
    const auto layout = pt::ui::XboxConcept(s, content);
    bool ok = layout.status_height == 44*s && layout.status_y + layout.status_height + 60*s < body_h;
    ok = ok && pt::ui::XboxTrackedWidth(body, 23*s, .7f*s, "BROWSE STORAGE") <= (layout.width - 12*s)*.59f - 76*s;
    ok = ok && pt::ui::XboxTrackedWidth(body, 23*s, .7f*s, "RESCAN") <= (layout.width - 12*s)*.41f - 76*s;
    ok = ok && pt::ui::XboxTrackedWidth(body, 18*s, s, "GAME DATA READY") +
               pt::ui::XboxTrackedWidth(body, 18*s, s, "FILES FOUND") + 80*s <= layout.width;
    ImGuiIO& io = ImGui::GetIO(); io.DisplaySize = ImVec2(w, h); io.DeltaTime = 1.0f/60;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("home", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::SetWindowFontScale(s);
    ImGui::SetCursorPos(ImVec2(mx, my));
    ImGui::PushFont(header, 27);
    pt::ui::XboxBumperBadge("LB", s); ImGui::SameLine(0, 18*s);
    for (const char* tab : {"HOME", "OPTIONS", "DEBUG"}) {
        ImGui::SmallButton(tab); ImGui::SameLine(0, 22*s);
    }
    pt::ui::XboxBumperBadge("RB", s);
    ok = ok && ImGui::GetItemRectMax().x <= w - mx && ImGui::GetItemRectMax().y <= body_y;
    ImGui::PopFont();
    ImGui::SetCursorPos(ImVec2(mx, body_y));
    ImGui::BeginChild("body", ImVec2(content, body_h));
    ImGui::SetCursorPos(ImVec2(layout.left, layout.play_y));
    pt::ui::XboxConceptCard("play", "PLAY P.T.", ">", nullptr, selected == 0, layout.width, layout.play_height,
                            s, header, 42, false, pt::ui::XboxCardStyle::Primary);
    ok = ok && ImGui::IsItemVisible() && ImGui::GetItemRectMax().x < w - mx;
    ImGui::SetCursorPos(ImVec2(layout.left, layout.secondary_y));
    const float gap = 12*s, browse = (layout.width - gap)*.59f;
    ImVec2 icon_pos = ImGui::GetCursorScreenPos();
    pt::ui::XboxConceptCard("browse", "BROWSE STORAGE", nullptr, nullptr, selected == 1, browse, layout.secondary_height,
                            s, body, 23, true, pt::ui::XboxCardStyle::Secondary);
    pt::ui::XboxFolderIcon(ImGui::GetWindowDrawList(), ImVec2(icon_pos.x + 37*s, icon_pos.y + layout.secondary_height*.5f), s);
    ok = ok && ImGui::IsItemVisible();
    ImGui::SameLine(0, gap);
    icon_pos = ImGui::GetCursorScreenPos();
    pt::ui::XboxConceptCard("rescan", "RESCAN", nullptr, nullptr, selected == 2, layout.width - browse - gap,
                            layout.secondary_height, s, body, 23, true, pt::ui::XboxCardStyle::Secondary);
    pt::ui::XboxRefreshIcon(ImGui::GetWindowDrawList(), ImVec2(icon_pos.x + 37*s, icon_pos.y + layout.secondary_height*.5f), s);
    ok = ok && ImGui::IsItemVisible() && ImGui::GetItemRectMax().x < w - mx;
    ImGui::SetCursorPos(ImVec2(layout.left, layout.status_y));
    pt::ui::XboxConceptStatusBar(layout.width, layout.status_height, s, body, status);
    ok = ok && ImGui::IsItemVisible() && ImGui::GetItemRectMax().y < footer_y;
    ImGui::EndChild();
    // Longest common footer (debug page). Icons use their cropped aspect ratios.
    ImGui::SetCursorPos(ImVec2(mx + 22*s, footer_y + 12*s));
    ImGui::PushFont(body, 21);
    for (const auto& hint : {std::pair{1.0f, "Choose"}, std::pair{1.0f, "Select"},
                             std::pair{1.0f, "Details"}, std::pair{1.5f, "Previous page"},
                             std::pair{1.5f, "Next page"}, std::pair{1.0f, "Back"}}) {
        ImGui::Dummy(ImVec2(30*s*hint.first, 30*s));
        ImGui::SameLine(0, 30*s*.27f); ImGui::TextUnformatted(hint.second);
        if (hint.second != std::string_view("Back")) ImGui::SameLine(0, 26*s);
    }
    ok = ok && ImGui::GetItemRectMax().x < w - mx && ImGui::GetItemRectMax().y < h - my;
    ImGui::PopFont();
    ImGui::End(); ImGui::PopStyleVar(); ImGui::Render();
    return ok;
}
static bool debug_frame(float h, int selected, ImFont* body, ImFont* header) {
    const float s = h/1080.0f, w = h*16/9;
    const float mx = .05f*w, my = .05f*h, footer = h-my-62*s, body_y = my+62*s;
    const auto layout = pt::ui::XboxConcept(s, w-2*mx);
    ImGuiIO& io = ImGui::GetIO(); io.DisplaySize = ImVec2(w, h); io.DeltaTime = 1.0f/60;
    ImGui::NewFrame(); ImGui::SetNextWindowPos(ImVec2(0, 0)); ImGui::SetNextWindowSize(ImVec2(w, h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("debug", nullptr, ImGuiWindowFlags_NoDecoration); ImGui::SetWindowFontScale(s);
    ImGui::SetCursorPos(ImVec2(mx + layout.left, body_y + 20*s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20*s, 16*s));
    ImGui::BeginChild("summary", ImVec2(layout.debug_width, 510*s), true);
    ImGui::PushFont(header, 27); ImGui::TextUnformatted("DIAGNOSTICS"); ImGui::PopFont();
    ImGui::Separator();
    const float row_w = ImGui::GetContentRegionAvail().x;
    pt::ui::XboxConceptCard("hud", "Telemetry HUD", "Off", nullptr, selected == 0, row_w, 54*s, s, body, 23);
    bool ok = ImGui::IsItemVisible();
    for (const char* line : {"Session log: OPEN", "Game-folder mirror: INACTIVE", "Bytes written:  12345", "Game data: ready"}) {
        ImGui::Separator(); ImGui::TextUnformatted(line);
        ok = ok && ImGui::IsItemVisible() && ImGui::GetItemRectMax().x < mx + layout.left + layout.debug_width;
    }
    ImGui::Separator();
    pt::ui::XboxConceptCard("export", "Flush & Export Logs Now", nullptr, nullptr, selected == 1, row_w, 56*s, s, body, 23);
    ok = ok && ImGui::IsItemVisible() && ImGui::GetItemRectMax().y < footer;
    ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::End(); ImGui::PopStyleVar(); ImGui::Render();
    return ok;
}
int main() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr;
    // Headless stand-in for the DX12 backend's dynamic font texture support.
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ImFont* body = io.Fonts->AddFontFromFileTTF("assets/fonts/PT-Body-Sans.ttf", 30);
    ImFont* header = io.Fonts->AddFontFromFileTTF("assets/fonts/Cinzel-SemiBold.ttf", 40);
    if (!body || !header) return 1;
    unsigned char* pixels = nullptr; int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    bool ok = pixels && w > 0 && h > 0;
    for (float height : {720.0f, 1080.0f, 2160.0f}) {
        bool visible = false;
        for (int selected = 0; selected < 3; ++selected) {
            ok = home_frame(height, selected, static_cast<pt::ui::XboxDataStatus>(selected), body, header) && ok;
        }
        for (int selected = 0; selected < 2; ++selected) ok = debug_frame(height, selected, body, header) && ok;
        ok = frame(height, 0, true, visible) && ok;
        ok = frame(height, 0, false, visible) && visible && ok;
        ok = frame(height, 8, true, visible) && ok;
        ok = frame(height, 8, false, visible) && visible && ok;
        ok = frame(height, 0, true, visible) && ok;
        ok = frame(height, 0, false, visible) && visible && ok;
    }
    ImGui::DestroyContext();
    std::puts(ok ? "Xbox concept layout: PASS" : "Xbox concept layout: FAIL");
    return ok ? 0 : 1;
}
