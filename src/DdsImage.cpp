// SPDX-License-Identifier: GPL-3.0-only
#include "DdsImage.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
namespace NMN::Grass {
namespace {
std::uint32_t U32(const std::uint8_t* p) {std::uint32_t v;std::memcpy(&v,p,4);return v;}
constexpr std::uint32_t FourCC(char a,char b,char c,char d) {return static_cast<std::uint32_t>(a)|static_cast<std::uint32_t>(b)<<8|static_cast<std::uint32_t>(c)<<16|static_cast<std::uint32_t>(d)<<24;}
struct Layout {unsigned block{},texel{};const char* name{};};
bool LayoutOf(DXGI_FORMAT format,Layout& out) {
    switch(format) {
    case DXGI_FORMAT_BC1_UNORM:out={8,0,"BC1"};return true;
    case DXGI_FORMAT_BC1_UNORM_SRGB:out={8,0,"BC1 sRGB"};return true;
    case DXGI_FORMAT_BC2_UNORM:out={16,0,"BC2"};return true;
    case DXGI_FORMAT_BC2_UNORM_SRGB:out={16,0,"BC2 sRGB"};return true;
    case DXGI_FORMAT_BC3_UNORM:out={16,0,"BC3"};return true;
    case DXGI_FORMAT_BC3_UNORM_SRGB:out={16,0,"BC3 sRGB"};return true;
    case DXGI_FORMAT_BC4_UNORM:out={8,0,"BC4"};return true;
    case DXGI_FORMAT_BC4_SNORM:out={8,0,"BC4 signed"};return true;
    case DXGI_FORMAT_BC5_UNORM:out={16,0,"BC5"};return true;
    case DXGI_FORMAT_BC5_SNORM:out={16,0,"BC5 signed"};return true;
    case DXGI_FORMAT_BC6H_UF16:out={16,0,"BC6H"};return true;
    case DXGI_FORMAT_BC6H_SF16:out={16,0,"BC6H signed"};return true;
    case DXGI_FORMAT_BC7_UNORM:out={16,0,"BC7"};return true;
    case DXGI_FORMAT_BC7_UNORM_SRGB:out={16,0,"BC7 sRGB"};return true;
    case DXGI_FORMAT_R8G8B8A8_UNORM:out={0,4,"R8G8B8A8"};return true;
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:out={0,4,"R8G8B8A8 sRGB"};return true;
    case DXGI_FORMAT_B8G8R8A8_UNORM:out={0,4,"B8G8R8A8"};return true;
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:out={0,4,"B8G8R8A8 sRGB"};return true;
    case DXGI_FORMAT_B8G8R8X8_UNORM:out={0,4,"B8G8R8X8"};return true;
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:out={0,4,"B8G8R8X8 sRGB"};return true;
    default:return false;
    }
}
}
std::string DdsImage::FormatName() const {Layout l;return LayoutOf(format,l)?l.name:"unknown";}
bool ReadDdsImage(const std::uint8_t* data,std::size_t size,DdsImage& out,std::string& error) {
    error.clear();
    if(!data||size<128||U32(data)!=FourCC('D','D','S',' ')||U32(data+4)!=124) {error="not a DDS file";return false;}
    const std::uint32_t flags=U32(data+8),height=U32(data+12),width=U32(data+16);
    const std::uint32_t pfFlags=U32(data+80),fourCC=U32(data+84),bits=U32(data+88);
    const std::uint32_t r=U32(data+92),g=U32(data+96),b=U32(data+100),a=U32(data+104),caps2=U32(data+112);
    if(caps2&0x200) {error="a cube map, not a flat texture";return false;}
    if(caps2&0x200000) {error="a volume texture, not a flat texture";return false;}
    DdsImage image;std::size_t offset=128;
    if((pfFlags&0x4)&&fourCC==FourCC('D','X','1','0')) {
        if(size<148) {error="its DX10 header is cut short";return false;}
        const std::uint32_t dxgi=U32(data+128),dimension=U32(data+132),misc=U32(data+136),arraySize=U32(data+140);
        if(dimension!=3||arraySize>1||(misc&0x4)) {error="not a single 2D texture";return false;}
        image.format=static_cast<DXGI_FORMAT>(dxgi);offset=148;
    } else if(pfFlags&0x4) {
        switch(fourCC) {
        case FourCC('D','X','T','1'):image.format=DXGI_FORMAT_BC1_UNORM;break;
        case FourCC('D','X','T','2'):case FourCC('D','X','T','3'):image.format=DXGI_FORMAT_BC2_UNORM;break;
        case FourCC('D','X','T','4'):case FourCC('D','X','T','5'):image.format=DXGI_FORMAT_BC3_UNORM;break;
        case FourCC('A','T','I','1'):case FourCC('B','C','4','U'):image.format=DXGI_FORMAT_BC4_UNORM;break;
        case FourCC('B','C','4','S'):image.format=DXGI_FORMAT_BC4_SNORM;break;
        case FourCC('A','T','I','2'):case FourCC('B','C','5','U'):image.format=DXGI_FORMAT_BC5_UNORM;break;
        case FourCC('B','C','5','S'):image.format=DXGI_FORMAT_BC5_SNORM;break;
        default:error="compressed as code "+std::to_string(fourCC)+", which the plugin does not read";return false;
        }
    } else if((pfFlags&0x40)&&bits==32&&g==0xFF00u&&r==0xFFu&&b==0xFF0000u&&a==0xFF000000u) image.format=DXGI_FORMAT_R8G8B8A8_UNORM;
    else if((pfFlags&0x40)&&bits==32&&g==0xFF00u&&r==0xFF0000u&&b==0xFFu&&a==0xFF000000u) image.format=DXGI_FORMAT_B8G8R8A8_UNORM;
    else if((pfFlags&0x40)&&bits==32&&g==0xFF00u&&r==0xFF0000u&&b==0xFFu&&a==0) image.format=DXGI_FORMAT_B8G8R8X8_UNORM;
    else {error="a pixel format other than BC1 to BC7 or 32-bit RGBA, BGRA or BGRX";return false;}
    Layout layout;
    if(!LayoutOf(image.format,layout)) {error="DXGI format "+std::to_string(static_cast<int>(image.format))+", which the plugin does not read";return false;}
    if(width<1||height<1||width>16384||height>16384) {error="it is "+std::to_string(width)+" x "+std::to_string(height)+": 1 to 16384 texels a side";return false;}
    const unsigned chain=static_cast<unsigned>(std::bit_width(std::max(width,height)));
    const unsigned mips=std::clamp((flags&0x20000)?U32(data+28):1u,1u,chain);
    std::size_t total=0;
    for(unsigned m=0;m<mips;++m) {
        const std::size_t w=std::max(1u,width>>m),h=std::max(1u,height>>m);
        const std::size_t pitch=layout.block?std::max<std::size_t>(1,(w+3)/4)*layout.block:w*layout.texel,rows=layout.block?std::max<std::size_t>(1,(h+3)/4):h;
        image.offsets.push_back(total);image.rowPitches.push_back(pitch);total+=pitch*rows;
    }
    if(offset+total>size) {error="its pixel data is cut short";return false;}
    image.width=width;image.height=height;image.mips=mips;
    image.bytes.assign(data+offset,data+offset+total);
    out=std::move(image);return true;
}
bool MakeDdsTexture(ID3D11Device* device,const DdsImage& image,Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& view,std::string& error) {
    view.Reset();
    if(!device||!image.mips||image.offsets.size()!=image.mips) {error="nothing to make";return false;}
    D3D11_TEXTURE2D_DESC desc{};desc.Width=image.width;desc.Height=image.height;desc.MipLevels=image.mips;desc.ArraySize=1;desc.Format=image.format;
    desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::vector<D3D11_SUBRESOURCE_DATA> initial(image.mips);
    for(unsigned m=0;m<image.mips;++m)initial[m]={image.bytes.data()+image.offsets[m],static_cast<UINT>(image.rowPitches[m]),0};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if(const HRESULT hr=device->CreateTexture2D(&desc,initial.data(),&texture);FAILED(hr)) {
        char code[16];std::snprintf(code,sizeof(code),"0x%08X",static_cast<unsigned>(hr));
        error=std::string("the device refused the texture (")+code+")";return false;
    }
    if(const HRESULT hr=device->CreateShaderResourceView(texture.Get(),nullptr,&view);FAILED(hr)) {
        char code[16];std::snprintf(code,sizeof(code),"0x%08X",static_cast<unsigned>(hr));
        view.Reset();error=std::string("the device refused the texture's view (")+code+")";return false;
    }
    return true;
}
}
