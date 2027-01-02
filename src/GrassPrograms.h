// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <filesystem>
#include <string>
#include "ShaderCache.h"
namespace NMN::Grass {
struct Programs {
    Microsoft::WRL::ComPtr<ID3DBlob> vertex,pixel;
    Microsoft::WRL::ComPtr<ID3DBlob> pixelSurface;
    Microsoft::WRL::ComPtr<ID3DBlob> captureVertex,capturePixel;
    Microsoft::WRL::ComPtr<ID3DBlob> captureRuleVertex,captureRulePixel;
    Microsoft::WRL::ComPtr<ID3DBlob> captureCutoutVertex,captureCutoutPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> groundVertex,groundPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> tuftPlace,tuftVertex,tuftPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> contactUpdate;
    Microsoft::WRL::ComPtr<ID3DBlob> pushUpdate;
    Microsoft::WRL::ComPtr<ID3DBlob> marksStamp;
    Microsoft::WRL::ComPtr<ID3DBlob> marksCut;
    Microsoft::WRL::ComPtr<ID3DBlob> bloodStamp;
    Microsoft::WRL::ComPtr<ID3DBlob> plantVertex,plantPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> plantPixelTextured,plantPixelDepth,plantPixelDepthTextured;
    Microsoft::WRL::ComPtr<ID3DBlob> meshVertex,meshPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> cardVertex,cardPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> cardDownVertex,cardDownPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> cardDrawVertex,cardDrawPixel;
    std::array<Microsoft::WRL::ComPtr<ID3DBlob>,2> cardDrawPixelDepth;
    Microsoft::WRL::ComPtr<ID3DBlob> crownVertex,crownPixel;
    Microsoft::WRL::ComPtr<ID3DBlob> earlyVertex,earlyPixel;
    std::array<Microsoft::WRL::ComPtr<ID3DBlob>,12> compute;
};
bool BuildPrograms(ShaderCache& cache,Programs& programs,std::string& error);
const Programs* PreparePrograms(std::string& error);
void UseShaderCache(const std::filesystem::path& folder);
const ShaderCache& ProgramCache();
}
