// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3dcompiler.h>
#include <filesystem>
#include <string>
#include <string_view>
namespace NMN::Grass {
struct ShaderJob {
    std::string_view source;const char* file{};const char* entry{};const char* target{};unsigned flags{};
    const D3D_SHADER_MACRO* macros{};
};
struct ShaderCacheStats {
    unsigned loaded{},compiled{};
    unsigned refused{};
    unsigned unwritten{};
};
class ShaderCache {
public:
    ShaderCache()=default;
    explicit ShaderCache(std::filesystem::path folder);
    bool Compile(const ShaderJob& job,ID3DBlob** code,std::string& error);
    const ShaderCacheStats& Stats() const {return stats_;}
    const std::filesystem::path& Folder() const {return folder_;}
    std::filesystem::path FileOf(const ShaderJob& job) const;
private:
    std::filesystem::path folder_;std::string compiler_;
    ShaderCacheStats stats_;
};
std::string ShaderKey(const ShaderJob& job,std::string_view compiler);
std::string ShaderCompilerVersion();
std::filesystem::path DefaultShaderCacheFolder();
}
