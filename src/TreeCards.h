// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <vector>
namespace NMN::Grass {
struct Constants;
struct CardVertex {float position[3]{};float uv[2]{};float normal[3]{0,0,1};float color[4]{1,1,1,1};};
static_assert(sizeof(CardVertex)==48);
struct CardDraw {std::uint32_t firstIndex{},indexCount{};ID3D11ShaderResourceView* diffuse{};float alpha=0.5f;bool twoSided=true,tint{},vertexAlpha{};float materialAlpha=1;};
struct CardMesh {std::vector<CardVertex> vertices;std::vector<std::uint32_t> indices;std::vector<CardDraw> draws;};
bool ReadGameVertices(const std::uint8_t* data,std::size_t size,std::uint64_t desc,std::uint32_t count,const float rows[12],bool colours,std::vector<CardVertex>& out,std::string& why);
struct CardLayout {
    unsigned cellWidth=128,cellHeight=256,columns=4,views=16,supersample=4,margin=4;
    unsigned above=0;float aboveAngle=30;
    unsigned Cells() const {return views+above;}
    unsigned Rows() const {return (Cells()+columns-1)/columns;}
    unsigned Width() const {return cellWidth*columns;}
    unsigned Height() const {return cellHeight*Rows();}
    unsigned Mips() const;
};
struct CardSizing {unsigned most=512,least=128;float texelUnits=8;};
unsigned CardCellFor(const CardSizing& sizing,unsigned margin,float radius,float height);
struct CardFit {float radius{},bottom{},top{},unitsPerTexel{},axis{},base{};bool valid{};};
CardFit FitCard(const CardMesh& mesh,const CardLayout& layout);
void CardAxes(unsigned view,unsigned views,float towards[3],float right[3]);
struct CardFrame {float towards[3]{},right[3]{},up[3]{0,0,1};float lo{},centre{},reach{};};
CardFrame CardFrameOf(const CardLayout& layout,const CardFit& fit,unsigned cell);
struct CardImage {unsigned width{},height{};std::vector<std::uint8_t> colour,normal;};
struct CardFiles {std::vector<std::uint8_t> colour,normal;};
void SpreadIntoEmpty(CardImage& image,const CardLayout& layout);
CardFiles FinishCard(CardImage image,const CardLayout& layout);
std::vector<std::uint8_t> EncodeBC3(const std::uint8_t* rgba,unsigned width,unsigned height);
std::vector<std::uint8_t> MakeDdsBC3(unsigned width,unsigned height,unsigned mips,const std::vector<std::uint8_t>& levels);
inline constexpr unsigned kCardFormat=3;
std::size_t CardLevelBytes(const CardLayout& layout,unsigned from=0);
class TreeCardBaker {
public:
    bool Bake(ID3D11Device* device,ID3D11DeviceContext* context,const CardMesh& mesh,const CardLayout& layout,const CardFit& fit,std::string& error);
    bool Collect(ID3D11DeviceContext* context,CardImage& out,bool wait,std::string& error);
    bool Pending() const {return pending_;}
private:
    bool Create(ID3D11Device* device,const CardLayout& layout,std::string& error);
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_,downVs_;Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_,downPs_;Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState_;Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> colour_,normal_,depth_,colourCard_,normalCard_,colourRead_,normalRead_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> colourTarget_,normalTarget_,colourCardTarget_,normalCardTarget_;Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthTarget_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> colourSamples_,normalSamples_;
    ID3D11Device* device_{};unsigned width_{},height_{},rowHeight_{};
    CardLayout pendingLayout_{};bool pending_{};
};
struct CardShape {float halfWidth{},low{},high{},reach{},top{},crowned{},pad[2]{};};
static_assert(sizeof(CardShape)==32);
CardShape ShapeOf(const CardFit& fit,const CardLayout& layout);
struct CardInstance {float place[4]{};float scale=1,card{},slice{},set{};};
static_assert(sizeof(CardInstance)==32);
struct CardPlace {unsigned card{},set{},slice{};};
void CardCorners(const CardLayout& layout,float& u0,float& u1,float& v0,float& v1);
void CardViews(unsigned views,float towardsX,float towardsY,float yaw,unsigned& first,unsigned& second,float& blend);
struct CardLight {
    float sun[4]{};float ambient[3][4]{};float brightness=1;bool debug{};bool soft=true;float minWidth=1.5f;float crown=0.6f,translucency=0.6f;
    bool parallax=true,pixelDepth=true;
    float crownEnd{},crownBlend=1024;
    float selfShadow=0.7f;
};
struct CardShadow {ID3D11ShaderResourceView* map{};float proj[3][16]{};float texel[4]{};float light[4]{};float reach{};float ends[3]{};};
struct DepthWay {bool values{},tests{};};
struct CardAir {float base[2]{},gust{},clock{},drift[2]{},gustTime{};};
struct CardWind {
    CardAir now,prev;float fronts[2]{0,1};float frontStrength{};
    float gustSize=2500,frontLength=520,frontWidth=3200,stormSpeed=260;
    float lean{},rock=0.5f,frequency=0.25f,calm{};
};
struct CardDrawStats {
    struct Pass {std::uint64_t draws{},timed{};double ms{},worstMs{},primitives{},shown{},pixels{};};
    Pass depth,colour;
};
struct CardHide {
    int x0{},y0{};unsigned across{};std::uint32_t levels[128]{};
    void Fade(int x,int y,unsigned level) {
        const int i=x-x0,j=y-y0;
        if(i<0||j<0||i>=static_cast<int>(across)||j>=static_cast<int>(across))return;
        const unsigned at=static_cast<unsigned>(j)*across+static_cast<unsigned>(i),shift=(at&7)*4;
        levels[at>>3]=(levels[at>>3]&~(15u<<shift))|(std::min(level,15u)<<shift);
    }
    void Hide(int x,int y) {Fade(x,y,15);}
};
inline constexpr unsigned kCardDrawFloats=268;
bool FillCardDraw(float* draw,const CardLight& light,const CardWind& wind,const CardHide& hidden,const CardShadow* shadow,const D3D11_VIEWPORT* bound);
void FillCardSet(float* draw,const CardLayout& layout);
struct CardSetViews {CardLayout layout;ID3D11ShaderResourceView* colour{};ID3D11ShaderResourceView* normal{};};
struct CardSet {CardLayout layout;unsigned count{};const std::uint8_t* colours{};const std::uint8_t* normals{};unsigned normalDrop{};};
class TreeCardRenderer {
public:
    bool SetCards(ID3D11Device* device,std::span<const CardSet> sets,std::span<const CardShape> shapes,std::string& error);
    bool SetCards(ID3D11Device* device,const CardLayout& layout,unsigned count,const std::uint8_t* colours,const std::uint8_t* normals,std::span<const CardShape> shapes,std::string& error,unsigned normalDrop=0) {
        const CardSet set{layout,count,colours,normals,normalDrop};
        return SetCards(device,std::span<const CardSet>(&set,1),shapes,error);
    }
    bool SetInstances(ID3D11Device* device,std::span<const CardInstance> instances,std::string& error);
    bool Ready() const {return !sets_.empty()&&trees_&&count_>0;}
    std::span<const CardSetViews> SetViews() const {return views_;}
    unsigned Instances() const {return count_;}
    unsigned Cards() const {return cards_;}
    void Reset();
    bool Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11RenderTargetView* motion,ID3D11DepthStencilView* depth,const Constants& constants,
        const CardLight& light,const CardWind& wind,const CardHide& hidden,DepthWay way,std::string& error,const D3D11_VIEWPORT* viewport=nullptr,bool depthDrawn=false,
        const CardShadow* shadow=nullptr);
    CardDrawStats TakeStats();
private:
    bool Create(ID3D11Device* device,std::string& error);
    void CollectTimers(ID3D11DeviceContext* context);
    struct Timer {Microsoft::WRL::ComPtr<ID3D11Query> disjoint,begin,end,statistics;bool pending{},depthOnly{};};
    std::array<Timer,8> timers_{};unsigned nextTimer_{};
    std::mutex statsMutex_;CardDrawStats stats_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_,psDepth_[2];
    Microsoft::WRL::ComPtr<ID3D11Buffer> frame_,draw_,trees_,shapes_;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shapesView_;
    struct Set {CardLayout layout;unsigned count{};Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> colour,normal;};
    struct Range {unsigned first{},count{};Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;};
    std::vector<Set> sets_;std::vector<Range> ranges_;std::vector<CardSetViews> views_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_,shadowSampler_;Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_[2],depthRead_[2];Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    ID3D11Device* device_{};unsigned count_{},cards_{};
};
}
