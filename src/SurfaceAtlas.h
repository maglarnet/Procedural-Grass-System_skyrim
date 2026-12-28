// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace NMN::Grass {
struct SurfaceImage {
    unsigned size{},mips{};
    DXGI_FORMAT format{DXGI_FORMAT_UNKNOWN};
    std::vector<std::uint8_t> bytes;
    std::vector<std::size_t> offsets,rowPitches;
    const char* FormatName() const;
};
bool ReadSurfaceAtlas(const std::uint8_t* data,std::size_t size,SurfaceImage& out,std::string& error);
class SurfaceAtlas {
public:
    bool Update(ID3D11Device* device,std::shared_ptr<const SurfaceImage> image,std::string& error);
    ID3D11ShaderResourceView* View() const {return view_.Get();}
    const SurfaceImage* Image() const {return image_.get();}
private:
    std::shared_ptr<const SurfaceImage> image_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view_;
};
}
