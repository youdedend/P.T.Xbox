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

    for forbidden in ("LoadLibraryA(", "GetModuleHandleA(", "D3DCompile(", "d3dcompiler.h"):
        for line in src.splitlines():
            stripped = line.lstrip()
            if stripped.startswith("//"):
                continue
            if forbidden in stripped:
                raise RuntimeError(f"Forbidden token {forbidden!r} still present in active line: {line}")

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
