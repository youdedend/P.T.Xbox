#!/usr/bin/env python3
"""Generate an AppContainer-clean imgui_impl_dx12_uwp.cpp with DXC-precompiled SM 6.0 DXIL shaders.

Eliminates:
  - GetModuleHandleA / LoadLibraryA("d3d12.dll") (forbidden in WINAPI_FAMILY_APP)
  - runtime D3DCompile / d3dcompiler_47.dll dependency and Frame-0 shader compile hitch
"""

from __future__ import annotations

import argparse
import pathlib
import subprocess
import sys

VS_HLSL = """\
cbuffer vertexBuffer : register(b0) {
    float4x4 ProjectionMatrix;
};
struct VS_INPUT {
    float2 pos : POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};
struct PS_INPUT {
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};
PS_INPUT main(VS_INPUT input) {
    PS_INPUT output;
    output.pos = mul(ProjectionMatrix, float4(input.pos.xy, 0.0f, 1.0f));
    output.col = input.col;
    output.uv  = input.uv;
    return output;
}
"""

PS_HLSL = """\
struct PS_INPUT {
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};
SamplerState sampler0 : register(s0);
Texture2D texture0 : register(t0);
float4 main(PS_INPUT input) : SV_Target {
    return input.col * texture0.Sample(sampler0, input.uv);
}
"""


def patch_source(src: str) -> str:
    src = src.replace("\r\n", "\n")

    old_inc = (
        "#include <d3dcompiler.h>\n"
        "#ifdef _MSC_VER\n"
        '#pragma comment(lib, "d3dcompiler") // Automatically link with d3dcompiler.lib as we are using D3DCompile() below.\n'
        "#endif"
    )
    if old_inc not in src:
        raise RuntimeError("Could not find d3dcompiler include block in imgui_impl_dx12.cpp")
    src = src.replace(old_inc, '#include "imgui_dx12_vs.h"\n#include "imgui_dx12_ps.h"', 1)

    start_marker = '        static HINSTANCE d3d12_dll = ::GetModuleHandleA("d3d12.dll");'
    end_marker = '        _PFN_D3D12_SERIALIZE_ROOT_SIGNATURE D3D12SerializeRootSignatureFn = (_PFN_D3D12_SERIALIZE_ROOT_SIGNATURE)(void*)::GetProcAddress(d3d12_dll, "D3D12SerializeRootSignature");'
    s_idx = src.find(start_marker)
    e_idx = src.find(end_marker)
    if s_idx < 0 or e_idx < 0 or e_idx < s_idx:
        raise RuntimeError("Could not find GetModuleHandleA/LoadLibraryA block in imgui_impl_dx12.cpp")
    e_end = src.find("\n", e_idx)
    src = (
        src[:s_idx]
        + "        _PFN_D3D12_SERIALIZE_ROOT_SIGNATURE D3D12SerializeRootSignatureFn = &::D3D12SerializeRootSignature;"
        + src[e_end:]
    )

    old_blobs = "    ID3DBlob* vertexShaderBlob;\n    ID3DBlob* pixelShaderBlob;"
    if old_blobs not in src:
        raise RuntimeError("Could not find shader blob declarations in imgui_impl_dx12.cpp")
    src = src.replace(old_blobs, "    // Precompiled SM 6.0 DXIL shaders (Xbox UWP)", 1)

    old_vs = (
        '        if (FAILED(D3DCompile(vertexShader, strlen(vertexShader), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, &vertexShaderBlob, nullptr)))\n'
        "            return false; // NB: Pass ID3DBlob* pErrorBlob to D3DCompile() to get error showing in (const char*)pErrorBlob->GetBufferPointer(). Make sure to Release() the blob!\n"
        "        psoDesc.VS = { vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize() };"
    )
    if old_vs not in src:
        raise RuntimeError("Could not find VS D3DCompile block in imgui_impl_dx12.cpp")
    src = src.replace(
        old_vs,
        "        (void)vertexShader;\n        psoDesc.VS = { g_imgui_dx12_vs, sizeof(g_imgui_dx12_vs) };",
        1,
    )

    old_ps = (
        '        if (FAILED(D3DCompile(pixelShader, strlen(pixelShader), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &pixelShaderBlob, nullptr)))\n'
        "        {\n"
        "            vertexShaderBlob->Release();\n"
        "            return false; // NB: Pass ID3DBlob* pErrorBlob to D3DCompile() to get error showing in (const char*)pErrorBlob->GetBufferPointer(). Make sure to Release() the blob!\n"
        "        }\n"
        "        psoDesc.PS = { pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize() };"
    )
    if old_ps not in src:
        raise RuntimeError("Could not find PS D3DCompile block in imgui_impl_dx12.cpp")
    src = src.replace(
        old_ps,
        "        (void)pixelShader;\n        psoDesc.PS = { g_imgui_dx12_ps, sizeof(g_imgui_dx12_ps) };",
        1,
    )

    src = src.replace("        vertexShaderBlob->Release();\n        pixelShaderBlob->Release();\n", "")
    src = src.replace("    vertexShaderBlob->Release();\n    pixelShaderBlob->Release();\n", "")

    src = _harden_create_device_objects(src)

    for forbidden in ("LoadLibraryA(", "GetModuleHandleA(", "D3DCompile(", "d3dcompiler.h"):
        for line in src.splitlines():
            stripped = line.lstrip()
            if stripped.startswith("//"):
                continue
            if forbidden in stripped:
                raise RuntimeError(f"Forbidden token {forbidden!r} still present in active line: {line}")

    return src



def _harden_create_device_objects(src: str) -> str:
    """Make the lazy CreateDeviceObjects() path safe and diagnosable on the console.

    Two defects in the stock backend, both lethal in a Release Xbox build where IM_ASSERT
    is a no-op:

      1. ``::CreateDXGIFactory1(IID_PPV_ARGS(&bd->pdxgiFactory)); IM_ASSERT(hr == S_OK);``
         and the very next line dereferences ``bd->pdxgiFactory``. A failed factory is an
         immediate null ``->CheckFeatureSupport`` => 0xC0000005 (read of address ~0).
      2. Every later failure (root signature, PSO, command allocator, command list, fence,
         event) only ``IM_ASSERT``s and falls through, so CreateDeviceObjects() returns
         true with ``pTexCmdAllocator/pTexCmdList`` still null -- and the first font-atlas
         upload calls ``bd->pTexCmdAllocator->Reset()`` on that null pointer.

    Both become logged ``return false``s. The device code creates its DXGI factory with
    CreateDXGIFactory2 on UWP, so the backend does too.
    """
    # 1. A real DXGI factory, created the same way the engine's own device code does it.
    old_factory = (
        "    HRESULT hr = ::CreateDXGIFactory1(IID_PPV_ARGS(&bd->pdxgiFactory));\n"
        "    IM_ASSERT(hr == S_OK);\n"
    )
    new_factory = (
        "    HRESULT hr = ::CreateDXGIFactory2(0, IID_PPV_ARGS(&bd->pdxgiFactory));\n"
        "    if (FAILED(hr) || bd->pdxgiFactory == nullptr)\n"
        "        return ImGui_ImplDX12_UwpFail(\"CreateDXGIFactory2\", hr);\n"
    )
    if old_factory not in src:
        raise RuntimeError("Could not find the CreateDXGIFactory1 block in imgui_impl_dx12.cpp")
    src = src.replace(old_factory, new_factory, 1)

    # 2. A failure reporter that survives Release (no IM_ASSERT) without needing a header.
    anchor = (
        "static ImGui_ImplDX12_Data* ImGui_ImplDX12_GetBackendData()\n"
        "{\n"
        "    return ImGui::GetCurrentContext() ? (ImGui_ImplDX12_Data*)ImGui::GetIO().BackendRendererUserData : nullptr;\n"
        "}\n"
    )
    if anchor not in src:
        raise RuntimeError("Could not find ImGui_ImplDX12_GetBackendData() in imgui_impl_dx12.cpp")
    helper = (
        "// Xbox UWP: IM_ASSERT is compiled out in Release, and a half-initialized backend\n"
        "// null-dereferences on the first font-atlas upload. Every failure is recorded here\n"
        "// (readable through ImGui_ImplDX12_UwpLastFailure/LastFailureHr) and returns false.\n"
        "static const char* g_imgui_dx12_uwp_failure = nullptr;\n"
        "static HRESULT     g_imgui_dx12_uwp_failure_hr = S_OK;\n"
        "static int         g_imgui_dx12_uwp_objects_state = 0; // 0 = not made yet, 1 = ready, 2 = failed\n"
        "extern \"C\" IMGUI_IMPL_API int           ImGui_ImplDX12_UwpDeviceObjectsState() { return g_imgui_dx12_uwp_objects_state; }\n"
        "extern \"C\" IMGUI_IMPL_API const char*   ImGui_ImplDX12_UwpLastFailure() { return g_imgui_dx12_uwp_failure; }\n"
        "extern \"C\" IMGUI_IMPL_API HRESULT       ImGui_ImplDX12_UwpLastFailureHr() { return g_imgui_dx12_uwp_failure_hr; }\n"
        "static bool ImGui_ImplDX12_UwpFail(const char* step, HRESULT hr)\n"
        "{\n"
        "    if (g_imgui_dx12_uwp_failure == nullptr)\n"
        "    {\n"
        "        g_imgui_dx12_uwp_failure = step;\n"
        "        g_imgui_dx12_uwp_failure_hr = hr;\n"
        "    }\n"
        "    g_imgui_dx12_uwp_objects_state = 2;\n"
        "    return false;\n"
        "}\n"
        "\n"
    )
    src = src.replace(anchor, helper + anchor, 1)

    # 2b. A device-loss / re-create cycle must probe again; InvalidateDeviceObjects clears
    # the objects, so the next NewFrame() has to re-run CreateDeviceObjects().
    old_invalidate = (
        "void    ImGui_ImplDX12_InvalidateDeviceObjects()\n"
        "{\n"
        "    ImGui_ImplDX12_Data* bd = ImGui_ImplDX12_GetBackendData();\n"
        "    if (!bd || !bd->pd3dDevice)\n"
        "        return;\n"
    )
    new_invalidate = (
        "void    ImGui_ImplDX12_InvalidateDeviceObjects()\n"
        "{\n"
        "    ImGui_ImplDX12_Data* bd = ImGui_ImplDX12_GetBackendData();\n"
        "    if (!bd || !bd->pd3dDevice)\n"
        "        return;\n"
        "    g_imgui_dx12_uwp_objects_state = 0;\n"
        "    bd->deviceObjectsFailed = false;\n"
    )
    if old_invalidate not in src:
        raise RuntimeError("Could not find ImGui_ImplDX12_InvalidateDeviceObjects()")
    src = src.replace(old_invalidate, new_invalidate, 1)

    # 3. Turn the silent per-object failures into logged returns.
    replacements = [
        (
            "    if (result_pipeline_state != S_OK)\n"
            "    {\n"
            "        return false;\n"
            "    }\n"
            "\n"
            "    psoDesc.pRootSignature = bd->pRootSignatureNearest;\n",
            "    if (result_pipeline_state != S_OK)\n"
            "        return ImGui_ImplDX12_UwpFail(\"CreateGraphicsPipelineState (linear)\", result_pipeline_state);\n"
            "\n"
            "    psoDesc.pRootSignature = bd->pRootSignatureNearest;\n",
        ),
        (
            "    result_pipeline_state = bd->pd3dDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&bd->pPipelineStateNearest));\n"
            "    if (result_pipeline_state != S_OK)\n"
            "        return false;\n",
            "    result_pipeline_state = bd->pd3dDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&bd->pPipelineStateNearest));\n"
            "    if (result_pipeline_state != S_OK)\n"
            "        return ImGui_ImplDX12_UwpFail(\"CreateGraphicsPipelineState (nearest)\", result_pipeline_state);\n",
        ),
        (
            "    hr = bd->pd3dDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&bd->pTexCmdAllocator));\n"
            "    IM_ASSERT(SUCCEEDED(hr));\n"
            "    hr = bd->pd3dDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, bd->pTexCmdAllocator, nullptr, IID_PPV_ARGS(&bd->pTexCmdList));\n"
            "    IM_ASSERT(SUCCEEDED(hr));\n"
            "    hr = bd->pTexCmdList->Close();\n"
            "    IM_ASSERT(SUCCEEDED(hr));\n",
            "    hr = bd->pd3dDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&bd->pTexCmdAllocator));\n"
            "    if (FAILED(hr) || bd->pTexCmdAllocator == nullptr)\n"
            "        return ImGui_ImplDX12_UwpFail(\"CreateCommandAllocator (texture upload)\", hr);\n"
            "    hr = bd->pd3dDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, bd->pTexCmdAllocator, nullptr, IID_PPV_ARGS(&bd->pTexCmdList));\n"
            "    if (FAILED(hr) || bd->pTexCmdList == nullptr)\n"
            "        return ImGui_ImplDX12_UwpFail(\"CreateCommandList (texture upload)\", hr);\n"
            "    hr = bd->pTexCmdList->Close();\n"
            "    if (FAILED(hr))\n"
            "        return ImGui_ImplDX12_UwpFail(\"texture upload command list Close\", hr);\n",
        ),
        (
            "    hr = bd->pd3dDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&bd->Fence));\n"
            "    IM_ASSERT(hr == S_OK);\n"
            "    bd->FenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);\n"
            "    IM_ASSERT(bd->FenceEvent != nullptr);\n",
            "    hr = bd->pd3dDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&bd->Fence));\n"
            "    if (FAILED(hr) || bd->Fence == nullptr)\n"
            "        return ImGui_ImplDX12_UwpFail(\"CreateFence\", hr);\n"
            "    bd->FenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);\n"
            "    if (bd->FenceEvent == nullptr)\n"
            "        return ImGui_ImplDX12_UwpFail(\"CreateEvent (fence)\", hr);\n"
            "    g_imgui_dx12_uwp_objects_state = 1;\n",
        ),
        (
            "        bd->pd3dDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&bd->pRootSignatureLinear));\n"
            "        blob->Release();\n",
            "        hr = bd->pd3dDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&bd->pRootSignatureLinear));\n"
            "        blob->Release();\n"
            "        if (FAILED(hr) || bd->pRootSignatureLinear == nullptr)\n"
            "            return ImGui_ImplDX12_UwpFail(\"CreateRootSignature (linear)\", hr);\n",
        ),
        (
            "        bd->pd3dDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&bd->pRootSignatureNearest));\n"
            "        blob->Release();\n",
            "        hr = bd->pd3dDevice->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&bd->pRootSignatureNearest));\n"
            "        blob->Release();\n"
            "        if (FAILED(hr) || bd->pRootSignatureNearest == nullptr)\n"
            "            return ImGui_ImplDX12_UwpFail(\"CreateRootSignature (nearest)\", hr);\n",
        ),
    ]
    for before, after in replacements:
        if before not in src:
            raise RuntimeError(f"Could not find a CreateDeviceObjects failure site: {before.splitlines()[0].strip()!r}")
        src = src.replace(before, after, 1)

    # 4. Belt and braces: never let a half-initialized backend reach UpdateTexture.
    old_pso = "    ID3D12PipelineState*        pPipelineStateNearest;\n"
    if old_pso not in src:
        raise RuntimeError("Could not find pPipelineStateNearest in ImGui_ImplDX12_Data")
    src = src.replace(old_pso, old_pso + "    bool                        deviceObjectsFailed;\n", 1)

    old_newframe = (
        "    if (!bd->pPipelineStateLinear)\n"
        "        if (!ImGui_ImplDX12_CreateDeviceObjects())\n"
        "            IM_ASSERT(0 && \"ImGui_ImplDX12_CreateDeviceObjects() failed!\");\n"
    )
    new_newframe = (
        "    if (!bd->pPipelineStateLinear)\n"
        "        if (!ImGui_ImplDX12_CreateDeviceObjects())\n"
        "        {\n"
        "            bd->deviceObjectsFailed = true;\n"
        "            return; // the caller skips the frame; the failure is in ImGui_ImplDX12_UwpLastFailure()\n"
        "        }\n"
    )
    if old_newframe not in src:
        raise RuntimeError("Could not find the ImGui_ImplDX12_NewFrame assert block")
    src = src.replace(old_newframe, new_newframe, 1)

    old_rdd = (
        "void ImGui_ImplDX12_RenderDrawData(ImDrawData* draw_data, ID3D12GraphicsCommandList* command_list)\n"
        "{\n"
        "    // Avoid rendering when minimized\n"
    )
    new_rdd = (
        "void ImGui_ImplDX12_RenderDrawData(ImDrawData* draw_data, ID3D12GraphicsCommandList* command_list)\n"
        "{\n"
        "    {\n"
        "        ImGui_ImplDX12_Data* bd_guard = ImGui_ImplDX12_GetBackendData();\n"
        "        if (bd_guard == nullptr || bd_guard->deviceObjectsFailed || bd_guard->pTexCmdAllocator == nullptr ||\n"
        "            bd_guard->pTexCmdList == nullptr)\n"
        "            return; // backend never finished initializing; UpdateTexture would use the null command objects\n"
        "    }\n"
        "\n"
        "    // Avoid rendering when minimized\n"
    )
    if old_rdd not in src:
        raise RuntimeError("Could not find ImGui_ImplDX12_RenderDrawData")
    src = src.replace(old_rdd, new_rdd, 1)

    return src


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", type=pathlib.Path, required=True)
    ap.add_argument("--out-dir", type=pathlib.Path, required=True)
    ap.add_argument("--dxc", type=pathlib.Path, default=None)
    ap.add_argument("--dxv", type=pathlib.Path, default=None)
    args = ap.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    patched = patch_source(args.input.read_text(encoding="utf-8"))
    (args.out_dir / "imgui_impl_dx12_uwp.cpp").write_text(patched, encoding="utf-8")

    vs_hlsl = args.out_dir / "imgui_vs.hlsl"
    ps_hlsl = args.out_dir / "imgui_ps.hlsl"
    vs_hlsl.write_text(VS_HLSL, encoding="utf-8")
    ps_hlsl.write_text(PS_HLSL, encoding="utf-8")

    if args.dxc is not None:
        for stage, src_hlsl, var_name, hdr_name, dxil_name in (
            ("vs_6_0", vs_hlsl, "g_imgui_dx12_vs", "imgui_dx12_vs.h", "imgui_dx12_vs.dxil"),
            ("ps_6_0", ps_hlsl, "g_imgui_dx12_ps", "imgui_dx12_ps.h", "imgui_dx12_ps.dxil"),
        ):
            dxil_path = args.out_dir / dxil_name
            hdr_path = args.out_dir / hdr_name
            subprocess.run(
                [
                    str(args.dxc),
                    "-nologo",
                    "-WX",
                    "-T",
                    stage,
                    "-E",
                    "main",
                    "-Vn",
                    var_name,
                    "-Fh",
                    str(hdr_path),
                    "-Fo",
                    str(dxil_path),
                    str(src_hlsl),
                ],
                check=True,
            )
            if args.dxv is not None:
                subprocess.run([str(args.dxv), str(dxil_path)], check=True)

    return 0


if __name__ == "__main__":
    sys.exit(main())