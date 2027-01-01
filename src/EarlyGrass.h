// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <string>
namespace NMN::Grass {
void EncodeGameNormal(const float normal[3],float encoded[2]);
void GrassFieldNormal(const float view[16],float normal[3]);
struct EarlyTargets {
    ID3D11Texture2D* depth{};ID3D11Texture2D* copy{};
    ID3D11ShaderResourceView* depthView{};ID3D11ShaderResourceView* copyView{};
    ID3D11RenderTargetView* normals{};ID3D11RenderTargetView* snow{};
    ID3D11RenderTargetView* own[2]{};
};
struct EarlyWritten {bool normals{};unsigned own{};};
class EarlyGrass {
public:
    bool Create(ID3D11Device* device,std::string& error);
    bool Created() const {return static_cast<bool>(ps_);}
    static bool Fits(const EarlyTargets& targets);
    static void FindOwn(ID3D11DeviceContext* context,ID3D11RenderTargetView* colour,ID3D11RenderTargetView* own[2]);
    void Before(ID3D11DeviceContext* context,const EarlyTargets& targets) const;
    EarlyWritten After(ID3D11DeviceContext* context,const EarlyTargets& targets,const float normal[3]);
private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blendOwn_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState_;Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
};
}
