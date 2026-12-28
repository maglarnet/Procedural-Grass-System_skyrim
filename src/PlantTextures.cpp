// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "PlantTextures.h"
#include "DdsImage.h"
#include "WorkFolder.h"
#include <wrl/client.h>
#include <atomic>
#include <chrono>
#include <fstream>
namespace NMN::Grass {
struct PlantTextures::Slot {
    std::string path;std::filesystem::path own;std::string stamp;
    RE::NiPointer<RE::NiTexture> texture;
    std::unique_ptr<DdsImage> image;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    unsigned width{},height{},mips{};std::string format,why;
    std::atomic<int> state{0};double ms{},makeMs{};bool reported{},kept{};
};
namespace {
ID3D11ShaderResourceView* ViewOf(RE::NiTexture* texture) {
    auto* source=texture?netimmerse_cast<RE::NiSourceTexture*>(texture):nullptr;
    if(!source||!source->rendererTexture)return nullptr;
    return reinterpret_cast<ID3D11ShaderResourceView*>(source->rendererTexture->resourceView);
}
double Since(std::chrono::steady_clock::time_point started) {return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();}
std::string StampOf(const std::filesystem::path& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data)||(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return {};
    return fmt::format("{:X}.{:X} {:X}.{:X}",data.nFileSizeHigh,data.nFileSizeLow,data.ftLastWriteTime.dwHighDateTime,data.ftLastWriteTime.dwLowDateTime);
}
std::vector<std::uint8_t> ReadWhole(const std::filesystem::path& path,std::string& why) {
    std::ifstream file(path,std::ios::binary);if(!file) {why="it could not be opened";return {};}
    file.seekg(0,std::ios::end);const std::streamoff size=file.tellg();file.seekg(0);
    if(size<=0||size>(std::streamoff{512}<<20)) {why=size<=0?"it is empty":"it is over 512 MiB";return {};}
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));file.read(reinterpret_cast<char*>(bytes.data()),size);
    if(file.gcount()!=size) {why="it could not be read whole";return {};}
    return bytes;
}
}
PlantTextures::PlantTextures()=default;
PlantTextures::~PlantTextures() {Stop();}
void PlantTextures::Stop() {
    if(worker_.joinable()) {worker_.request_stop();wake_.notify_all();worker_.join();}
}
void PlantTextures::Refresh() {std::lock_guard guard(lock_);refresh_=true;}
void PlantTextures::Want(std::uint64_t revision,const std::vector<std::string>& paths,const std::filesystem::path& work) {
    std::lock_guard guard(lock_);
    if(revision==revision_)return;
    revision_=revision;work_=work;queue_.clear();
    const bool refresh=std::exchange(refresh_,false);
    retired_=std::move(slots_);slots_.clear();
    WorkFolder folder;folder.folder=work;
    bool any=false;
    for(const auto& path:paths) {
        auto slot=std::make_shared<Slot>();slot->path=path;
        for(auto& c:slot->path)if(c=='/')c='\\';
        if(!slot->path.empty()) {
            if(auto own=folder.Own(slot->path);!own.empty())
                if(auto stamp=StampOf(own);!stamp.empty()) {slot->own=std::move(own);slot->stamp=std::move(stamp);}
            if(!slot->own.empty()&&!refresh)
                for(const auto& old:retired_)
                    if(old->state.load(std::memory_order_acquire)==1&&old->view&&old->own==slot->own&&old->stamp==slot->stamp) {
                        slot->view=old->view;slot->width=old->width;slot->height=old->height;slot->mips=old->mips;slot->format=old->format;
                        slot->kept=slot->reported=true;slot->state.store(1,std::memory_order_release);break;
                    }
            if(!slot->kept) {queue_.push_back(slot);any=true;}
        }
        slots_.push_back(std::move(slot));
    }
    if(any&&!worker_.joinable())worker_=std::jthread([this](std::stop_token stop){Run(stop);});
    wake_.notify_one();
}
void PlantTextures::Run(std::stop_token stop) {
    while(!stop.stop_requested()) {
        std::shared_ptr<Slot> slot;
        {
            std::unique_lock guard(lock_);
            wake_.wait(guard,stop,[this]{return !queue_.empty();});
            if(stop.stop_requested())return;
            slot=queue_.front();queue_.pop_front();
        }
        const auto started=std::chrono::steady_clock::now();
        if(!slot->own.empty()) {
            std::string why;const auto bytes=ReadWhole(slot->own,why);
            auto image=std::make_unique<DdsImage>();
            const bool read=!bytes.empty()&&ReadDdsImage(bytes.data(),bytes.size(),*image,why);
            std::lock_guard guard(lock_);
            if(read) {
                slot->ms=Since(started);slot->width=image->width;slot->height=image->height;slot->mips=image->mips;slot->format=image->FormatName();
                slot->image=std::move(image);slot->state.store(3,std::memory_order_release);continue;
            }
            slot->why=fmt::format("{} could not be read: {}",PathText(slot->own),why);slot->own.clear();
        }
        RE::NiPointer<RE::NiTexture> texture;
        RE::BSShaderManager::GetTexture(slot->path.c_str(),true,texture,false);
        slot->ms=Since(started);
        const bool loaded=texture&&netimmerse_cast<RE::NiSourceTexture*>(texture.get());
        slot->texture=std::move(texture);
        slot->state.store(loaded?1:2,std::memory_order_release);
    }
}
void PlantTextures::Make(ID3D11Device* device) {
    std::lock_guard guard(lock_);
    retired_.clear();
    if(!device)return;
    for(const auto& slot:slots_) {
        if(slot->state.load(std::memory_order_acquire)!=3||!slot->image)continue;
        const auto started=std::chrono::steady_clock::now();std::string why;
        const bool made=MakeDdsTexture(device,*slot->image,slot->view,why);
        slot->image.reset();slot->makeMs=Since(started);
        if(made)slot->state.store(1,std::memory_order_release);
        else {
            slot->why=fmt::format("the texture from {} could not be made: {}",PathText(slot->own),why);slot->own.clear();slot->view.Reset();
            slot->state.store(0,std::memory_order_release);queue_.push_back(slot);wake_.notify_one();
        }
        break;
    }
}
std::vector<ID3D11ShaderResourceView*> PlantTextures::Views() const {
    std::lock_guard guard(lock_);
    std::vector<ID3D11ShaderResourceView*> views(slots_.size(),nullptr);
    for(std::size_t i=0;i<slots_.size();++i)
        if(slots_[i]->state.load(std::memory_order_acquire)==1)views[i]=slots_[i]->view?slots_[i]->view.Get():ViewOf(slots_[i]->texture.get());
    return views;
}
PlantTextures::Counts PlantTextures::Own() const {
    std::lock_guard guard(lock_);
    Counts counts;
    for(const auto& slot:slots_)if(!slot->own.empty()) {++counts.own;if(slot->kept)++counts.kept;}
    return counts;
}
std::vector<std::string> PlantTextures::TakeReports() {
    std::lock_guard guard(lock_);
    std::vector<std::string> lines;
    for(auto& slot:slots_) {
        const int state=slot->state.load(std::memory_order_acquire);
        if(!state||state==3||slot->reported)continue;
        slot->reported=true;
        if(state==1&&slot->view) {
            lines.push_back(fmt::format("{} read from the work folder ({}) in {:.1f} ms and made in {:.1f} ms: {} x {}, {} mips, {}",slot->path,PathText(slot->own),slot->ms,slot->makeMs,
                slot->width,slot->height,slot->mips,slot->format));
        } else if(state==1) {
            const bool view=ViewOf(slot->texture.get())!=nullptr;
            lines.push_back(fmt::format("{} loaded in {:.1f} ms{}{}",slot->path,slot->ms,view?"":", but the game has not made it a GPU texture (it waits)",
                slot->why.empty()?std::string{}:fmt::format(", through the game: {}",slot->why)));
        }
        else lines.push_back(fmt::format("{} did not load ({:.1f} ms): is the mod that ships it installed and the path as its NIF gives it? Its plant is not drawn{}",slot->path,slot->ms,
            !slot->why.empty()?fmt::format(" (and {})",slot->why):work_.empty()?std::string{"; under MO2 a texture added while the game runs is seen only after a restart, unless NMN_WorkFolder names the mod's folder"}:std::string{}));
    }
    return lines;
}
}
