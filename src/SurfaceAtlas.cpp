// SPDX-License-Identifier: GPL-3.0-only
#include "SurfaceAtlas.h"
#include <algorithm>
#include <cstring>
namespace NMN::Grass {
namespace {
std::uint32_t U32(const std::uint8_t* p) {std::uint32_t v;std::memcpy(&v,p,4);return v;}
constexpr std::uint32_t FourCC(char a,char b,char c,char d) {return static_cast<std::uint32_t>(a)|static_cast<std::uint32_t>(b)<<8|static_cast<std::uint32_t>(c)<<16|static_cast<std::uint32_t>(d)<<24;}
}
const char* SurfaceImage::FormatName() const {
    switch(format) {
    case DXGI_FORMAT_R8G8B8A8_UNORM:return "R8G8B8A8";
    case DXGI_FORMAT_B8G8R8A8_UNORM:return "B8G8R8A8";
    case DXGI_FORMAT_BC7_UNORM:return "BC7";
    default:return "unknown";
    }
}
bool ReadSurfaceAtlas(const std::uint8_t* data,std::size_t size,SurfaceImage& out,std::string& error) {
    error.clear();
    if(!data||size<128||U32(data)!=FourCC('D','D','S',' ')||U32(data+4)!=124) {error="not a DDS file";return false;}
    const std::uint32_t flags=U32(data+8),height=U32(data+12),width=U32(data+16),mipCount=(flags&0x20000)?std::max(1u,U32(data+28)):1u;
    const std::uint32_t pfFlags=U32(data+80),fourCC=U32(data+84),bits=U32(data+88);
    const std::uint32_t r=U32(data+92),g=U32(data+96),b=U32(data+100),a=U32(data+104),caps2=U32(data+112);
    if(caps2&0x200) {error="a cube map, not a flat texture";return false;}
    if(caps2&0x200000) {error="a volume texture, not a flat texture";return false;}
    SurfaceImage image;std::size_t offset=128;
    if((pfFlags&0x4)&&fourCC==FourCC('D','X','1','0')) {
        if(size<148) {error="its DX10 header is cut short";return false;}
        const std::uint32_t dxgi=U32(data+128),dimension=U32(data+132),arraySize=U32(data+140);
        if(dimension!=3||arraySize>1) {error="not a single 2D texture";return false;}
        image.format=static_cast<DXGI_FORMAT>(dxgi);offset=148;
    } else if((pfFlags&0x40)&&bits==32&&r==0xFFu&&g==0xFF00u&&b==0xFF0000u&&(a==0xFF000000u)) image.format=DXGI_FORMAT_R8G8B8A8_UNORM;
    else if((pfFlags&0x40)&&bits==32&&r==0xFF0000u&&g==0xFF00u&&b==0xFFu&&(a==0xFF000000u)) image.format=DXGI_FORMAT_B8G8R8A8_UNORM;
    else if(pfFlags&0x4) {error="compressed as '"+std::string(reinterpret_cast<const char*>(data+84),4)+"': use uncompressed RGBA or BC7 (BC1, BC3 and BC5 lose the colour and light channels)";return false;}
    else {error="a pixel format other than 32-bit RGBA or BGRA";return false;}
    if(image.format!=DXGI_FORMAT_R8G8B8A8_UNORM&&image.format!=DXGI_FORMAT_B8G8R8A8_UNORM&&image.format!=DXGI_FORMAT_BC7_UNORM) {
        error="DXGI format "+std::to_string(static_cast<int>(image.format))+": use R8G8B8A8_UNORM, B8G8R8A8_UNORM or BC7_UNORM (not sRGB)";return false;
    }
    if(width!=height||width<64||width>8192||(width&(width-1))) {error="it is "+std::to_string(width)+" x "+std::to_string(height)+": the atlas is square, a power of two from 64 to 8192";return false;}
    const bool block=image.format==DXGI_FORMAT_BC7_UNORM;
    image.size=width;
    unsigned levels=0;
    std::size_t total=0;
    for(unsigned m=0;m<mipCount&&m<14;++m) {
        const std::size_t s=std::max<std::size_t>(1,width>>m);
        const std::size_t pitch=block?std::max<std::size_t>(1,(s+3)/4)*16:s*4,rows=block?std::max<std::size_t>(1,(s+3)/4):s;
        if(offset+total+pitch*rows>size)break;
        image.offsets.push_back(total);image.rowPitches.push_back(pitch);total+=pitch*rows;++levels;
    }
    if(levels==0) {error="its pixel data is cut short";return false;}
    if(levels<mipCount&&levels<2) {error="its mips are cut short";return false;}
    image.mips=levels;
    image.bytes.assign(data+offset,data+offset+total);
    out=std::move(image);return true;
}
bool SurfaceAtlas::Update(ID3D11Device* device,std::shared_ptr<const SurfaceImage> image,std::string& error) {
    if(image==image_)return true;
    image_=std::move(image);texture_.Reset();view_.Reset();
    if(!image_||!device)return true;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=image_->size;desc.MipLevels=image_->mips;desc.ArraySize=1;desc.Format=image_->format;
    desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::vector<D3D11_SUBRESOURCE_DATA> initial(image_->mips);
    for(unsigned m=0;m<image_->mips;++m)initial[m]={image_->bytes.data()+image_->offsets[m],static_cast<UINT>(image_->rowPitches[m]),0};
    if(FAILED(device->CreateTexture2D(&desc,initial.data(),&texture_))||FAILED(device->CreateShaderResourceView(texture_.Get(),nullptr,&view_))) {
        texture_.Reset();view_.Reset();error="the surface atlas texture could not be created";return false;
    }
    return true;
}
}
