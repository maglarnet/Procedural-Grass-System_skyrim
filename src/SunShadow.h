// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassSelection.h"
#include "ShadowCopy.h"
#include <cstdint>
#include <string>
#include <d3d11.h>
namespace NMN::Grass::SunShadow {
void NoteHook(bool installed);
// `casters`: the grass draws its own shadows into the first cascade after this; `otherReaders`: plants or tree cards read the map too.
void Capture(ID3D11Device* device,ID3D11DeviceContext* context,bool casters,bool otherReaders);
bool FirstCascade(ID3D11Device* device,ID3D11DepthStencilView*& depth,D3D11_VIEWPORT& viewport,float worldToMap[16],std::string& why);
// The first cascade's map; `rest` is the one the further cascades are read from, or null when they are in the same map.
ID3D11ShaderResourceView* Read(const float adjust[3],const float toSun[3],float strength,ShadowFrame& frame,ID3D11ShaderResourceView*& rest);
ID3D11ShaderResourceView* Peek(const float adjust[3],const float toSun[3],float strength,ShadowFrame& frame);
struct Status {
    bool on{};std::uint32_t cascades{},mapSize{};float ends[kShadowCascades]{},texel[kShadowCascades]{};
    std::uint64_t captures{},reads{};ShadowCopy copied{ShadowCopy::All};std::string off{"not read yet"};
};
Status Last();
}
