// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "TreeCards.h"
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
namespace NMN::Grass {
struct CrownVertex {std::uint16_t position[4]{};std::uint16_t uv[2]{};std::int8_t normal[4]{0,0,127,0};std::uint8_t color[4]{255,255,255,255};};
static_assert(sizeof(CrownVertex)==20);
struct CrownElement {float centre[3]{};std::uint32_t end{};};
static_assert(sizeof(CrownElement)==16);
inline constexpr std::uint32_t kCrownTwoSided=1,kCrownTint=2,kCrownVertexAlpha=4;
struct CrownDraw {
    std::uint32_t firstVertex{},vertexCount{},firstIndex{},indexCount{},firstElement{},elementCount{},texture{},flags{};
    float alpha{},materialAlpha=1,leaf{},pad{};
};
static_assert(sizeof(CrownDraw)==48);
struct CrownModel {
    float low[3]{},size[3]{1,1,1};
    std::vector<std::string> textures;std::vector<CrownDraw> draws;
    std::vector<CrownVertex> vertices;std::vector<std::uint16_t> indices;std::vector<CrownElement> elements;
    bool Empty() const {return draws.empty();}
    std::size_t Bytes() const {return vertices.size()*sizeof(CrownVertex)+indices.size()*2+elements.size()*sizeof(CrownElement)+draws.size()*sizeof(CrownDraw);}
};
bool BuildCrown(const CardMesh& mesh,std::span<const std::string> textures,std::uint32_t seed,CrownModel& out,std::string& why);
unsigned DropRepeatedShapes(CrownModel& model,std::uint64_t& triangles);
inline constexpr std::size_t kSimplifyLeast=64;
struct ShapeLevel {std::vector<std::uint16_t> indices;float error{};};
std::vector<ShapeLevel> SimplifyShape(std::span<const float> positions,std::span<const float> uvs,std::span<const std::uint16_t> indices,unsigned levels);
inline constexpr std::uint32_t kCrownFormat=1;
std::vector<std::uint8_t> WriteCrown(const CrownModel& model);
bool ReadCrown(std::span<const std::uint8_t> bytes,CrownModel& out,std::string& why);
bool ReadCrownNames(std::span<const std::uint8_t> head,std::vector<std::string>& names);
std::string CrownTextureName(std::string_view path);
struct CrownTexture {std::uint32_t format{},width{},height{},mips{};std::vector<std::uint8_t> levels;};
std::size_t CrownLevelBytes(std::uint32_t format,unsigned width,unsigned height);
std::size_t CrownTextureBytes(const CrownTexture& texture);
std::vector<std::uint8_t> MakeCrownDds(const CrownTexture& texture);
bool ReadCrownDds(std::span<const std::uint8_t> bytes,CrownTexture& out,std::string& why);
struct CrownRange {float end{},blend=1024,leafPixels=3,leastShare=0.1f,trunkPixels=1;};
struct CrownLevel {std::uint32_t firstIndex{},indexCount{};float error{};};
struct CrownUpload {
    struct Model {CrownModel data;unsigned vertexBase{},indexBase{},elementBase{},drawBase{};std::vector<unsigned> textures;bool crowned{};std::vector<std::vector<CrownLevel>> levels;};
    struct Texture {std::string name;CrownTexture data;};
    std::vector<Model> models;std::vector<Texture> textures;
    std::vector<std::uint8_t> vertices,indices,elements,drawData;std::vector<std::uint32_t> drawIds;
    unsigned crowned{};std::size_t meshBytes{},textureBytes{};
    unsigned repeatedShapes{},simplifiedShapes{},levels{};std::uint64_t repeatedTriangles{},triangles{};double milliseconds{};
};
std::unique_ptr<CrownUpload> PrepareCrowns(std::vector<CrownModel> models,std::unordered_map<std::string,CrownTexture> textures,std::span<const CardShape> shapes);
struct CrownTree {float place[4]{};float scale=1,card{},slice{},set{};};
static_assert(sizeof(CrownTree)==32);
struct CrownTrees {std::vector<CrownTree> trees;std::unordered_map<std::int64_t,std::vector<unsigned>> cells;};
std::shared_ptr<const CrownTrees> PrepareCrownTrees(std::span<const CardInstance> trees);
struct CrownStats {CardDrawStats passes;unsigned trees{},inRange{},models{},draws{};std::uint64_t indices{},fullIndices{};double cpuMs{},cpuWorstMs{};unsigned cpuCalls{};};
inline constexpr float kCrownBand=1.3f;
class TreeCrownRenderer {
public:
    bool Start(ID3D11Device* device,std::unique_ptr<CrownUpload> upload,std::string& error);
    bool Upload(ID3D11DeviceContext* context,std::size_t budget,std::string& error);
    bool Ready() const {return ready_;}
    bool Uploading() const {return started_&&!ready_;}
    unsigned Models() const {return data_?data_->crowned:0u;}
    std::size_t MeshBytes() const {return data_?data_->meshBytes:0u;}
    std::size_t TextureBytes() const {return data_?data_->textureBytes:0u;}
    unsigned Textures() const {return static_cast<unsigned>(views_.size());}
    unsigned UploadFrames() const {return uploadFrames_;}
    double UploadWorstMs() const {return uploadWorstMs_;}
    void SetTrees(std::shared_ptr<const CrownTrees> trees);
    void Reset();
    bool Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11RenderTargetView* motion,ID3D11DepthStencilView* depth,const Constants& constants,
        const CardLight& light,const CardWind& wind,const CardHide& hidden,DepthWay way,const CrownRange& range,std::string& error,const D3D11_VIEWPORT* viewport=nullptr,
        bool depthDrawn=false,const CardShadow* shadow=nullptr,std::span<const CardSetViews> cardSets={});
    CrownStats TakeStats();
    unsigned RepeatedShapes() const {return data_?data_->repeatedShapes:0u;}
    std::uint64_t RepeatedTriangles() const {return data_?data_->repeatedTriangles:0u;}
    std::uint64_t Triangles() const {return data_?data_->triangles:0u;}
    unsigned SimplifiedShapes() const {return data_?data_->simplifiedShapes:0u;}
    unsigned Levels() const {return data_?data_->levels:0u;}
    double PrepareMs() const {return data_?data_->milliseconds:0.0;}
private:
    bool Create(ID3D11Device* device,std::string& error);
    void Select(const float camera[3],const CardHide& hidden,const CrownRange& range);
    void Gather(const Constants& constants,const CardWind& wind);
    void CollectTimers(ID3D11DeviceContext* context);
    struct Timer {Microsoft::WRL::ComPtr<ID3D11Query> disjoint,begin,end,statistics;bool pending{},depthOnly{};};
    std::array<Timer,8> timers_{};unsigned nextTimer_{};
    std::mutex statsMutex_;CrownStats stats_{};
    std::unique_ptr<CrownUpload> data_;std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> views_;
    std::size_t vertexDone_{},indexDone_{},elementDone_{};unsigned textureDone_{};
    bool started_{},ready_{};unsigned uploadFrames_{};double uploadWorstMs_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> frame_,draw_,prune_,vertices_,indices_,elements_,drawData_,drawIds_,instances_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> elementsView_,drawDataView_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> clampSampler_,shadowSampler_,wrapSampler_;Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_[2],depthRead_[2];Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    ID3D11Device* device_{};unsigned instanceCapacity_{};
    std::shared_ptr<const CrownTrees> trees_;bool treesChanged_{};
    struct Batch {unsigned model{},first{},count{};};
    std::vector<Batch> batches_;std::vector<CrownTree> selected_;
    float selectedAt_[3]{};CardHide selectedHidden_{};CrownRange selectedRange_{};bool selectedValid_{};
    struct Run {unsigned model{},first{},count{},bandFirst{},bandCount{};};
    struct Band {unsigned first{},count{};float nearest{};};
    struct Seen {float key{};unsigned tree{};};
    std::vector<CrownTree> visible_;std::vector<Run> runs_;std::vector<Band> bands_;std::vector<Seen> seen_;
    float gatheredView_[16]{},gatheredProjection_[16]{},gatheredAdjust_[3]{};unsigned selection_{},gatheredSelection_{~0u};
    std::vector<unsigned> order_;
};
}
