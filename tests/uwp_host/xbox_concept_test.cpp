#include "engine/ui/xbox_concept_layout.h"
#include "engine/ui/xbox_concept_widgets.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>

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
    for (int i = 0; i < 8; ++i) {
        ImGui::PushID(i);
        int before = ImGui::GetWindowDrawList()->VtxBuffer.Size;
        pt::ui::XboxConceptCard("row", i == 7 ? "DSU controllers" : "A setting", "On",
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
int main() {
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr;
    unsigned char* pixels = nullptr; int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    bool ok = pixels && w > 0 && h > 0;
    for (float height : {720.0f, 1080.0f, 2160.0f}) {
        bool visible = false;
        ok = frame(height, 0, true, visible) && ok;
        ok = frame(height, 0, false, visible) && visible && ok;
        ok = frame(height, 7, true, visible) && ok;
        ok = frame(height, 7, false, visible) && visible && ok;
        ok = frame(height, 0, true, visible) && ok;
        ok = frame(height, 0, false, visible) && visible && ok;
    }
    ImGui::DestroyContext();
    std::puts(ok ? "Xbox concept layout: PASS" : "Xbox concept layout: FAIL");
    return ok ? 0 : 1;
}
