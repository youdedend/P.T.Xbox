#pragma once

// Minimal inbox Windows SDK <d3d12.h> helper shim for PT_XBOX_UWP (no Agility SDK <d3dx12/d3dx12.h>).
#include <d3d12.h>

struct CD3DX12_RESOURCE_BARRIER : public D3D12_RESOURCE_BARRIER {
    static inline CD3DX12_RESOURCE_BARRIER Transition(
        ID3D12Resource* pResource,
        D3D12_RESOURCE_STATES stateBefore,
        D3D12_RESOURCE_STATES stateAfter,
        UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
        D3D12_RESOURCE_BARRIER_FLAGS flags = D3D12_RESOURCE_BARRIER_FLAG_NONE) noexcept {
        CD3DX12_RESOURCE_BARRIER result{};
        D3D12_RESOURCE_BARRIER& barrier = result;
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = flags;
        barrier.Transition.pResource = pResource;
        barrier.Transition.StateBefore = stateBefore;
        barrier.Transition.StateAfter = stateAfter;
        barrier.Transition.Subresource = subresource;
        return result;
    }

    static inline CD3DX12_RESOURCE_BARRIER UAV(ID3D12Resource* pResource) noexcept {
        CD3DX12_RESOURCE_BARRIER result{};
        D3D12_RESOURCE_BARRIER& barrier = result;
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.UAV.pResource = pResource;
        return result;
    }
};

struct CD3DX12_TEXTURE_COPY_LOCATION : public D3D12_TEXTURE_COPY_LOCATION {
    CD3DX12_TEXTURE_COPY_LOCATION() noexcept : D3D12_TEXTURE_COPY_LOCATION{} {}

    CD3DX12_TEXTURE_COPY_LOCATION(ID3D12Resource* pRes, UINT sub) noexcept : D3D12_TEXTURE_COPY_LOCATION{} {
        pResource = pRes;
        Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        SubresourceIndex = sub;
    }

    CD3DX12_TEXTURE_COPY_LOCATION(ID3D12Resource* pRes, const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& footprint) noexcept
        : D3D12_TEXTURE_COPY_LOCATION{} {
        pResource = pRes;
        Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        PlacedFootprint = footprint;
    }
};

struct CD3DX12_RESOURCE_DESC : public D3D12_RESOURCE_DESC {
    static inline CD3DX12_RESOURCE_DESC Buffer(
        UINT64 width,
        D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE,
        UINT64 alignment = 0) noexcept {
        CD3DX12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Alignment = alignment;
        desc.Width = width;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        desc.Flags = flags;
        return desc;
    }
};
