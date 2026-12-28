// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace NMN::Grass {
struct DdsImage {
    unsigned width{},height{},mips{};
    DXGI_FORMAT format{DXGI_FORMAT_UNKNOWN};
    std::vector<std::uint8_t> bytes;
    std::vector<std::size_t> offsets,rowPitches;
    std::string FormatName() const;
};
bool ReadDdsImage(const std::uint8_t* data,std::size_t size,DdsImage& out,std::string& error);
bool MakeDdsTexture(ID3D11Device* device,const DdsImage& image,Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& view,std::string& error);
}
