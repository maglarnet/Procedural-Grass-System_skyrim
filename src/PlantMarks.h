// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "PlantAtlasShaders.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <span>
#include <string>
#include <vector>
namespace NMN::Grass {
// A complex grass atlas holds the colours in its upper half and the normals in its lower one.
inline constexpr char PlantMarkSource[]=NMN_PLANT_ATLAS_HLSL R"hlsl(
Texture2D<float4> PlantTexture : register(t0);
RWByteAddressBuffer Answer : register(u0);
[numthreads(1,1,1)] void MarkCS() {
    float texWidth,texHeight;PlantTexture.GetDimensions(texWidth,texHeight);
    const float complex=PlantAtlas(PlantTexture,float2(texWidth,texHeight));
    Answer.Store4(0,asuint(float4(texWidth,texHeight,complex,1)));
}
)hlsl";
// Asks the GPU once about each plant texture, so that no pixel has to. The textures are the game's or read from the work folder, in any format the card can sample; only the card reads them all.
class PlantMarks {
public:
    struct Mark {bool known{},complex{};float width{},height{};};
    bool Create(ID3D11Device* device,std::string& error);
    // Every frame with the textures now in use: asks about the new ones, takes the answers that are in, and lets go of the rest. Never waits. Leaves compute slots t0 and u0 empty.
    void Update(ID3D11DeviceContext* context,std::span<ID3D11ShaderResourceView* const> textures);
    Mark Of(ID3D11ShaderResourceView* texture) const;
private:
    struct Asked {Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture;Microsoft::WRL::ComPtr<ID3D11Buffer> answer;Mark mark;};
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_;Microsoft::WRL::ComPtr<ID3D11Buffer> written_;Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> view_;
    std::vector<Asked> asked_;
};
}
