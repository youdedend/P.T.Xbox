#ifdef _WIN32

#include "engine/render/d3d12/backend/d3d12_internal.h"

#include <imgui.h>
#include <imgui_impl_dx12.h>

#include "engine/core/log.h"
#ifdef PT_XBOX_UWP
#include "uwp_platform.h"
#endif

namespace pt::gpu::d3d12 {
namespace {

uint32_t ViewIndex(DescriptorHeap& heap, D3D12_CPU_DESCRIPTOR_HANDLE cpu) {
    const SIZE_T increment = heap.Cpu(1).ptr - heap.Cpu(0).ptr;
    return static_cast<uint32_t>((cpu.ptr - heap.Cpu(0).ptr) / increment);
}

}

bool DeviceImpl::InitImGui(Format target_format) {
    ImGui_ImplDX12_InitInfo info;
    info.Device = bridge_.Get();
    info.CommandQueue = bridge_.Queue();
    info.NumFramesInFlight = static_cast<int>(options_.frames_in_flight);
    info.RTVFormat = ToDxgi(target_format);
    info.DSVFormat = DXGI_FORMAT_UNKNOWN;
    info.UserData = this;
    info.SrvDescriptorHeap = views_.Heap();
    info.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo* i, D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
        auto* self = static_cast<DeviceImpl*>(i->UserData);
        const uint32_t index = self->Views().Allocate(1);
        *cpu = self->Views().Cpu(index);
        *gpu = self->Views().Gpu(index);
    };
    info.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo* i, D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE) {
        auto* self = static_cast<DeviceImpl*>(i->UserData);
        self->Views().Free(ViewIndex(self->Views(), cpu), 1);
    };
    if (!ImGui_ImplDX12_Init(&info)) {
        LogError("d3d12 backend: ImGui_ImplDX12_Init failed");
        return false;
    }
    imgui_ = true;
    return true;
}

#ifdef PT_XBOX_UWP
// The UWP backend copy (tools/dx12/patch_imgui_dx12_uwp.py) reports which lazy
// CreateDeviceObjects() step failed, because IM_ASSERT is compiled out in Release and a
// half-built backend would otherwise null-dereference on the first font-atlas upload.
// These must stay outside any namespace: extern "C" inside an unnamed namespace would get
// internal linkage and fail to find the backend's definition.
// 0 = not made yet, 1 = ready, 2 = failed.
extern "C" int ImGui_ImplDX12_UwpDeviceObjectsState();
extern "C" const char* ImGui_ImplDX12_UwpLastFailure();
extern "C" HRESULT ImGui_ImplDX12_UwpLastFailureHr();
#endif

int DeviceImpl::ImGuiDeviceObjectsState() const {
#ifdef PT_XBOX_UWP
    return imgui_ ? ImGui_ImplDX12_UwpDeviceObjectsState() : -1;
#else
    // Desktop uses the unpatched upstream backend, which has no such reporting.
    return imgui_ ? 1 : -1;
#endif
}

const char* DeviceImpl::ImGuiLastFailure() const {
#ifdef PT_XBOX_UWP
    const char* step = imgui_ ? ImGui_ImplDX12_UwpLastFailure() : nullptr;
    return step ? step : "none";
#else
    return "n/a";
#endif
}

long DeviceImpl::ImGuiLastFailureHr() const {
#ifdef PT_XBOX_UWP
    return imgui_ ? static_cast<long>(ImGui_ImplDX12_UwpLastFailureHr()) : 0L;
#else
    return 0L;
#endif
}

void DeviceImpl::ImGuiNewFrame() {
    if (!imgui_) {
        return;
    }
    ImGui_ImplDX12_NewFrame();
#ifdef PT_XBOX_UWP
    // NewFrame() creates the PSOs, root signatures and the texture-upload command list on
    // its first call and used to swallow a failure behind a compiled-out IM_ASSERT, leaving
    // pTexCmdAllocator/pTexCmdList null for the font-atlas upload. Name the failing step in
    // pt_boot.log once, so the next hardware report says exactly what the console rejected.
    if (ImGui_ImplDX12_UwpDeviceObjectsState() == 2 && !imgui_device_objects_failure_logged_) {
        imgui_device_objects_failure_logged_ = true;
        const char* step = ImGui_ImplDX12_UwpLastFailure();
        LogError("d3d12 backend: ImGui device objects failed at {} (0x{:08X}): the status screen cannot draw",
                 step ? step : "an unrecorded step", static_cast<uint32_t>(ImGui_ImplDX12_UwpLastFailureHr()));
        pt::uwp::BootLogStep("ImGui D3D12 device objects failed");
    }
#endif
}

void DeviceImpl::RenderImGui(gpu::CommandList& list, ImDrawData* data) {
    if (!imgui_ || !data) {
        return;
    }
    auto& cl = static_cast<CommandListImpl&>(list);
    ImGui_ImplDX12_RenderDrawData(data, cl.List());
    cl.ResumeAfterNative();
}

void DeviceImpl::ShutdownImGui() {
    if (imgui_) {
        WaitIdle();
        ImGui_ImplDX12_Shutdown();
        imgui_ = false;
    }
}

}

#endif
