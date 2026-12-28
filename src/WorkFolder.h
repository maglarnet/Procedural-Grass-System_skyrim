// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <Windows.h>
#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <string>
#include <string_view>
namespace NMN::Grass {
inline std::filesystem::path PathFromText(std::string_view text) {
    if(text.empty())return {};
    const int size=static_cast<int>(text.size());
    if(const int wide=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),size,nullptr,0);wide>0) {
        std::wstring out(static_cast<std::size_t>(wide),L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),size,out.data(),wide);
        return out;
    }
    return std::filesystem::path(std::string(text));
}
inline std::string PathText(const std::filesystem::path& path) {
    const auto& wide=path.native();if(wide.empty())return {};
    const int size=WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),nullptr,0,nullptr,nullptr);
    std::string out(static_cast<std::size_t>(std::max(size,0)),'\0');
    if(size>0)WideCharToMultiByte(CP_UTF8,0,wide.data(),static_cast<int>(wide.size()),out.data(),size,nullptr,nullptr);
    return out;
}
inline bool IsFile(const std::filesystem::path& path) {
    const DWORD a=GetFileAttributesW(path.c_str());return a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_DIRECTORY);
}
inline bool IsFolder(const std::filesystem::path& path) {
    const DWORD a=GetFileAttributesW(path.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY);
}
struct WorkFolder {
    std::string text;
    std::filesystem::path folder;
    std::string problem,note;
    bool On() const {return !folder.empty();}
    std::filesystem::path Own(const std::filesystem::path& data) const {
        if(folder.empty()||data.empty()||data.is_absolute()||data.has_root_name()||data.has_root_directory())return {};
        for(const auto& part:data)if(part==L"..")return {};
        const auto normal=data.lexically_normal();
        const auto first=*normal.begin();
        const bool underData=_wcsicmp(first.c_str(),L"Data")==0;
        const auto inside=underData?normal.lexically_relative(first):normal;
        if(inside.empty()||inside==L"."||*inside.begin()==L"..")return {};
        return folder/inside;
    }
    std::filesystem::path Find(const std::filesystem::path& data) const {
        const auto own=Own(data);
        return !own.empty()&&IsFile(own)?own:data;
    }
};
inline WorkFolder ReadWorkFolder(std::string_view text) {
    WorkFolder work;work.text=std::string(text);
    if(text.empty())return work;
    const auto path=PathFromText(text);
    if(text.front()=='"'||text.back()=='"') {work.problem="write the path without quotes";return work;}
    if(!path.is_absolute()) {work.problem="it is not a whole path with its drive (as D:\\MO2\\mods\\My Grass Mod)";return work;}
    if(!IsFolder(path)) {work.problem="there is no such folder";return work;}
    work.folder=path.lexically_normal();
    if(!work.folder.has_filename())work.folder=work.folder.parent_path();
    if(!IsFolder(work.folder/"SKSE"/"Plugins"/"NMN_GrassSystem"))
        work.note="it has no SKSE\\Plugins\\NMN_GrassSystem folder: name the mod's own folder, the one that holds SKSE and textures";
    return work;
}
}
