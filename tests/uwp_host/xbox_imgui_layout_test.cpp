#include "engine/ui/xbox_imgui_layout.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace {
bool Frame(float width, float height, bool options, int selected, bool& visible, bool& rendered) {
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(width, height);
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("parent", nullptr, ImGuiWindowFlags_NoDecoration);
    ImGui::SetCursorPos(ImVec2(width * 0.05f, height * 0.1f));
    const float scale = height / 1080.0f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28 * scale, 24 * scale));
    ImGui::BeginChild(options ? "options" : "home", ImVec2(std::min(width * .9f * .42f, 580 * scale), height * .75f),
                      ImGuiChildFlags_AlwaysUseWindowPadding);
    const float left = ImGui::GetWindowPos().x;
    const float inner_left = ImGui::GetCursorScreenPos().x;
    bool ok = inner_left > left;
    const std::array<const char*, 12> names = {"VSync    On", "FPS cap    60", "HDR output    Off", "Controller vibration    On",
        "Telemetry HUD    On", "DSU IP part 1    192", "DSU IP part 2    168", "DSU IP part 3    1", "DSU IP part 4    1",
        "DSU port    26760", "DSU controller    0", "DSU connection    Connect"};
    const int count = options ? 12 : 6;
    for (int i = 0; i < count; ++i) {
        ImGui::PushID(i);
        const int before = ImGui::GetWindowDrawList()->VtxBuffer.Size;
        pt::ui::XboxSelectable(options ? names[static_cast<size_t>(i)] : "Play P.T.", i == selected, 60 * scale);
        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        if (i == selected) {
            visible = ImGui::IsItemVisible();
            rendered = ImGui::GetWindowDrawList()->VtxBuffer.Size > before;
            ok = ok && max.x - min.x > 100 * scale;
            if (!visible && options) ImGui::SetScrollHereY(0.5f);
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
}
int main() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    bool ok = pixels && width > 0 && height > 0;
    for (float h : {720.0f, 1080.0f, 2160.0f}) {
        bool visible = false, rendered = false;
        ok = Frame(h * 16 / 9, h, false, 0, visible, rendered) && visible && rendered && ok;
        // Prime the child window, then scroll to DSU's last row and check it
        // becomes visible and emits actual geometry on the following frame.
        ok = Frame(h * 16 / 9, h, true, 11, visible, rendered) && ok;
        ok = Frame(h * 16 / 9, h, true, 11, visible, rendered) && visible && rendered && ok;
    }
    ImGui::DestroyContext();
    std::puts(ok ? "Xbox ImGui selectable layout: PASS" : "Xbox ImGui selectable layout: FAIL");
    return ok ? 0 : 1;
}
