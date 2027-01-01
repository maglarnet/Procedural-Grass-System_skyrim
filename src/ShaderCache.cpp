// SPDX-License-Identifier: GPL-3.0-only
#include "ShaderCache.h"
#include <Windows.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <system_error>
#include <vector>
namespace NMN::Grass {
namespace {
using Digest=std::array<std::uint8_t,32>;
constexpr std::array<char,8> kMagic{'N','M','N','S','H','D','R','1'};
constexpr std::uint64_t kLargestShader=16u<<20;
struct Header {std::array<char,8> magic;Digest key;std::uint64_t size;Digest sum;};
static_assert(sizeof(Header)==80);
class Sha256 {
public:
    Sha256() {
        if(BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)algorithm_=nullptr;
        else if(BCryptCreateHash(algorithm_,&hash_,nullptr,0,nullptr,0,0)<0)hash_=nullptr;
    }
    ~Sha256() {if(hash_)BCryptDestroyHash(hash_);if(algorithm_)BCryptCloseAlgorithmProvider(algorithm_,0);}
    Sha256(const Sha256&)=delete;Sha256& operator=(const Sha256&)=delete;
    void Add(const void* data,std::size_t size) {
        if(hash_&&BCryptHashData(hash_,static_cast<PUCHAR>(const_cast<void*>(data)),static_cast<ULONG>(size),0)<0) {BCryptDestroyHash(hash_);hash_=nullptr;}
    }
    void Part(std::string_view text) {const std::uint64_t size=text.size();Add(&size,sizeof(size));Add(text.data(),text.size());}
    bool Finish(Digest& out) {return hash_&&BCryptFinishHash(hash_,out.data(),static_cast<ULONG>(out.size()),0)>=0;}
private:
    BCRYPT_ALG_HANDLE algorithm_{};BCRYPT_HASH_HANDLE hash_{};
};
bool KeyOf(const ShaderJob& job,std::string_view compiler,Digest& out) {
    Sha256 hash;hash.Part(job.source);hash.Part(job.entry);hash.Part(job.target);hash.Part(compiler);hash.Add(&job.flags,sizeof(job.flags));
    if(job.macros)for(const auto* m=job.macros;m->Name;++m) {hash.Part(m->Name);hash.Part(m->Definition?m->Definition:"");}
    return hash.Finish(out);
}
std::string Hex(const Digest& digest) {
    constexpr char digits[]="0123456789abcdef";std::string out;
    for(const auto b:digest) {out+=digits[b>>4];out+=digits[b&15];}
    return out;
}
bool SumOf(const void* data,std::size_t size,Digest& out) {Sha256 hash;hash.Add(data,size);return hash.Finish(out);}
enum class Found {Nothing,Broken,Good};
Found Load(const std::filesystem::path& path,const Digest& key,ID3DBlob** code) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return Found::Nothing;
    const auto length=static_cast<std::uint64_t>(in.tellg());in.seekg(0);
    Header header{};
    if(length<=sizeof(header)||!in.read(reinterpret_cast<char*>(&header),sizeof(header)))return Found::Broken;
    if(header.magic!=kMagic||header.key!=key||header.size>kLargestShader||header.size!=length-sizeof(header))return Found::Broken;
    Microsoft::WRL::ComPtr<ID3DBlob> blob;if(FAILED(D3DCreateBlob(static_cast<SIZE_T>(header.size),&blob)))return Found::Broken;
    if(!in.read(static_cast<char*>(blob->GetBufferPointer()),static_cast<std::streamsize>(header.size)))return Found::Broken;
    Digest sum{};if(!SumOf(blob->GetBufferPointer(),blob->GetBufferSize(),sum)||sum!=header.sum)return Found::Broken;
    *code=blob.Detach();return Found::Good;
}
bool Save(const std::filesystem::path& path,const Digest& key,ID3DBlob* code) {
    Header header{kMagic,key,code->GetBufferSize(),{}};
    if(!SumOf(code->GetBufferPointer(),code->GetBufferSize(),header.sum))return false;
    auto part=path;part+=L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    {
        std::ofstream out(part,std::ios::binary|std::ios::trunc);
        out.write(reinterpret_cast<const char*>(&header),sizeof(header));
        out.write(static_cast<const char*>(code->GetBufferPointer()),static_cast<std::streamsize>(code->GetBufferSize()));
        out.close();
        if(!out) {DeleteFileW(part.c_str());return false;}
    }
    if(MoveFileExW(part.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
    DeleteFileW(part.c_str());return false;
}
}
std::string ShaderKey(const ShaderJob& job,std::string_view compiler) {Digest key{};return KeyOf(job,compiler,key)?Hex(key):std::string{};}
std::string ShaderCompilerVersion() {
    std::string out=std::to_string(D3D_COMPILER_VERSION);
    const HMODULE module=GetModuleHandleW(D3DCOMPILER_DLL_W);if(!module)return out;
    std::wstring path(32768,L'\0');path.resize(GetModuleFileNameW(module,path.data(),static_cast<DWORD>(path.size())));
    DWORD ignored{};const DWORD size=GetFileVersionInfoSizeW(path.c_str(),&ignored);if(!size)return out;
    std::vector<std::uint8_t> info(size);VS_FIXEDFILEINFO* fixed{};UINT length{};
    if(GetFileVersionInfoW(path.c_str(),0,size,info.data())&&VerQueryValueW(info.data(),L"\\",reinterpret_cast<void**>(&fixed),&length)&&fixed&&length>=sizeof(*fixed))
        out+=":"+std::to_string(fixed->dwFileVersionMS)+"."+std::to_string(fixed->dwFileVersionLS);
    return out;
}
std::filesystem::path DefaultShaderCacheFolder() {
    std::wstring base(32768,L'\0');base.resize(GetEnvironmentVariableW(L"LOCALAPPDATA",base.data(),static_cast<DWORD>(base.size())));
    const std::filesystem::path root(base);
    return root.is_absolute()?root/L"NMN_GrassSystem"/L"ShaderCache"/NMN_GRASS_VERSION:std::filesystem::path{};
}
ShaderCache::ShaderCache(std::filesystem::path folder):folder_(std::move(folder)) {
    if(folder_.empty())return;
    std::error_code failed;std::filesystem::create_directories(folder_,failed);
    if(!std::filesystem::is_directory(folder_,failed)) {folder_.clear();return;}
    compiler_=ShaderCompilerVersion();
}
std::filesystem::path ShaderCache::FileOf(const ShaderJob& job) const {
    const auto key=folder_.empty()?std::string{}:ShaderKey(job,compiler_);
    return key.empty()?std::filesystem::path{}:folder_/(key+".cso");
}
bool ShaderCache::Compile(const ShaderJob& job,ID3DBlob** code,std::string& error) {
    Digest key{};const bool keyed=!folder_.empty()&&KeyOf(job,compiler_,key);
    const auto path=keyed?folder_/(Hex(key)+".cso"):std::filesystem::path{};
    if(keyed)switch(Load(path,key,code)) {
        case Found::Good:++stats_.loaded;return true;
        case Found::Broken:++stats_.refused;break;
        case Found::Nothing:break;
    }
    Microsoft::WRL::ComPtr<ID3DBlob> diagnostic;
    if(FAILED(D3DCompile(job.source.data(),job.source.size(),job.file,job.macros,nullptr,job.entry,job.target,job.flags,0,code,&diagnostic))) {
        error=diagnostic?std::string(static_cast<const char*>(diagnostic->GetBufferPointer()),diagnostic->GetBufferSize()):std::string("NMN shader compilation failed: ")+job.entry;
        return false;
    }
    ++stats_.compiled;
    if(keyed&&!Save(path,key,*code))++stats_.unwritten;
    return true;
}
}
