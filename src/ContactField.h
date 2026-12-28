// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include "Marks.h"
namespace NMN::Grass::Contact {
inline constexpr float kDefaultRange=2048,kDefaultCellSize=3;
inline constexpr std::uint32_t kTileCells=8,kMinTexels=64;
inline constexpr std::uint32_t kMaxTexels=2040;
inline constexpr float kHealedFloor=1.0e6f;
inline constexpr float kEdgeRise=96;
inline constexpr std::uint32_t kMaxBoxes=64,kMaxShapesPerBox=64,kMaxShapes=kMaxBoxes*kMaxShapesPerBox;
inline constexpr float kSettleRise=320;
inline constexpr std::uint32_t kMaxWaves=32;
inline constexpr float kWaveLean=2;
inline constexpr float kFrontTrailDip=0.5f,kShoutDip=1.0f;

struct Layout {
    std::uint32_t texels{1368};
    float cellSize{kDefaultCellSize};
    float WorldSize() const {return static_cast<float>(texels)*cellSize;}
    float Reach() const {return WorldSize()*0.5f;}
    std::uint32_t TilesPerSide() const {return texels/kTileCells;}
    bool operator==(const Layout&) const=default;
};
inline Layout LayoutFor(float range,float cellSize) {
    Layout layout;layout.cellSize=std::clamp(cellSize,0.5f,16.0f);
    const float wanted=std::ceil(2*std::max(range,1.0f)/layout.cellSize);
    const auto rounded=(static_cast<std::uint32_t>(std::min(wanted,65536.0f))+7u)&~7u;
    layout.texels=std::clamp(rounded,kMinTexels,kMaxTexels);
    return layout;
}
struct Cell {float floor{kHealedFloor},ground{};std::uint32_t lean{};float age{},held{};};
static_assert(sizeof(Cell)==20);
struct UpdateConstants {
    float posOffset[2]{};std::uint32_t arrayOrigin[2]{};std::int32_t validMargin[2]{};
    float timeDelta{};std::uint32_t boxCount{};float healRate{},edgeSoftness{0.45f},minFootprint{6},wakeSpread{0.5f};
    std::uint32_t texels{1368};float cellSize{kDefaultCellSize};std::uint32_t waveCount{};float pad{};
};
static_assert(sizeof(UpdateConstants)==64);
struct Wave {
    float origin[2]{};float groundZ{};float strength{};
    float slope[2]{};float band[2]{};
    float axis[2]{};float width{},spread{};
    float fade[2]{};
    float trail{},keep{-1};
    bool Cone() const {return axis[0]*axis[0]+axis[1]*axis[1]>0.25f;}
};
static_assert(sizeof(Wave)==64);
inline void WaveBounds(const Wave& wave,float (&low)[2],float (&high)[2]) {
    if(!wave.Cone()) {low[0]=low[1]=-wave.band[1];high[0]=high[1]=wave.band[1];return;}
    low[0]=low[1]=1e30f;high[0]=high[1]=-1e30f;
    const float side[2]{-wave.axis[1],wave.axis[0]};
    for(const float along:{std::max(wave.band[0],0.0f),std::max(wave.band[1],0.0f)})for(const float sign:{-1.0f,1.0f}) {
        const float lateral=sign*(wave.width+along*wave.spread);
        for(int k=0;k<2;++k) {const float v=wave.axis[k]*along+side[k]*lateral;low[k]=std::min(low[k],v);high[k]=std::max(high[k],v);}
    }
}
inline constexpr float kBlastMinForce=16,kBlastFullForce=120,kBlastMinRadius=16,kBlastMaxRadius=2048;
inline constexpr float kSpellBlastForce=60;
inline float BlastStrength(float force,float scale) {return force<kBlastMinForce?0.0f:std::clamp(std::sqrt(force/kBlastFullForce)*scale,0.0f,1.0f);}
struct BlastFront {float reach{},seconds{};};
inline BlastFront FrontFor(float radius) {const float reach=1.3f*radius;return {reach,0.2f+reach/3000.0f};}
inline float FrontAt(const BlastFront& front,float age) {return front.reach*std::sqrt(std::clamp(age/std::max(front.seconds,1e-3f),0.0f,1.0f));}
inline float BlastHeightFade(float aboveGround,float radius) {return std::clamp(1.0f-std::max(aboveGround-32.0f,0.0f)/std::max(0.75f*radius,1.0f),0.0f,1.0f);}
inline constexpr float kConeMinForce=5,kConeFullForce=85;
inline float ConeStrength(float force,float scale) {return force<kConeMinForce?0.0f:std::clamp(std::sqrt(force/kConeFullForce)*scale,0.0f,1.0f);}
inline float ConeHeightFade(float lowerEdgeAboveGround,float radius) {return std::clamp(1.0f-std::max(lowerEdgeAboveGround,0.0f)/std::max(radius,64.0f),0.0f,1.0f);}
inline constexpr float kWakeReach=64;
inline float WakeRadius(bool arrow,float collisionRadius) {return arrow?16.0f:std::max(collisionRadius*2.5f,16.0f);}
inline float WakeStrength(bool arrow,float lowerEdgeAboveGround,float scale) {
    return std::clamp((arrow?0.7f:0.85f)*scale,0.0f,1.0f)*std::clamp(1.0f-std::max(lowerEdgeAboveGround,0.0f)/kWakeReach,0.0f,1.0f);
}
inline Wave Capsule(float fromX,float fromY,float toX,float toY,float radius,float strength) {
    Wave w;const float dx=toX-fromX,dy=toY-fromY,length=std::sqrt(dx*dx+dy*dy);
    w.origin[0]=fromX;w.origin[1]=fromY;w.strength=strength;
    if(length>1e-3f) {w.axis[0]=dx/length;w.axis[1]=dy/length;} else w.axis[0]=1;
    w.band[0]=0;w.band[1]=length+0.5f*radius;w.width=radius;w.spread=0;w.fade[0]=1e6f;w.fade[1]=2e6f;
    return w;
}
enum class Shot {Arrow,Beam,Other};
inline float ImpactRadius(Shot shot,float collisionRadius) {return shot==Shot::Arrow?40.0f:shot==Shot::Beam?64.0f:std::max(collisionRadius*6.0f,64.0f);}
inline float ImpactStrength(Shot shot,float scale) {return std::clamp((shot==Shot::Arrow?0.5f:shot==Shot::Beam?0.6f:0.7f)*scale,0.0f,1.0f);}
inline constexpr float kDownwashRadius=768,kDownwashHeight=1536;
inline float DownwashStrength(bool cruising,float altitude,float scale) {
    return std::clamp((cruising?0.5f:1.0f)*scale,0.0f,1.0f)*std::clamp(1.0f-std::max(altitude,0.0f)/kDownwashHeight,0.0f,1.0f);
}
inline constexpr float kLandMinSeconds=0.3f,kLandMinDrop=32,kLandFullDrop=400,kLandMinRadius=48,kLandMaxRadius=512;
inline float LandingStrength(float drop,float scale) {return drop<kLandMinDrop?0.0f:std::clamp(std::sqrt(drop/kLandFullDrop)*scale,0.0f,1.0f);}
inline float LandingRadius(float bodyRadius,float strength) {return std::clamp(bodyRadius*0.7f*(0.6f+0.8f*strength),kLandMinRadius,kLandMaxRadius);}
struct LandingTrack {
    bool air{};float peak{},seconds{};
    bool Step(bool inAir,float z,float dt,float& drop) {
        if(inAir) {
            if(!air) {air=true;peak=z;seconds=0;}
            peak=std::max(peak,z);seconds+=std::max(dt,0.0f);return false;
        }
        if(!air)return false;
        air=false;drop=std::max(peak-z,0.0f);
        return seconds>=kLandMinSeconds;
    }
};
inline constexpr std::uint32_t kMaxLandingWaves=8;
inline constexpr int kBluntPoints=3;
inline constexpr float kBluntFirst=0.6f,kFistRadius=8,kBluntPower=1.5f,kBluntFootprintCap=24;
inline float BluntRadius(float length) {return std::clamp(0.12f*length,6.0f,16.0f);}
inline constexpr float kSlamReach=24,kSlamRadius=64,kSlamPowerRadius=112,kSlamTwoHandedRadius=160,kSlamStrength=0.45f,kSlamPowerStrength=0.9f;
struct Box {
    float minExtent[2]{},maxExtent[2]{};std::uint32_t indexStart{},indexEnd{};
    float motion[2]{};float groundZ{},widthScale{1},footprintCap{28},lay{1};
};
static_assert(sizeof(Box)==48);
struct Mover {float minExtent[2]{},maxExtent[2]{},velocity[2]{},pad[2]{};};
static_assert(sizeof(Mover)==32);
inline constexpr std::uint32_t kPushTexels=344;
inline constexpr float kPushCellSize=6;
inline constexpr float kPushHeight=96;
inline constexpr std::uint32_t kMaxPushShapesPerBox=16;
inline constexpr float kPushFrequency=1.4f,kPushHoldScale=3,kPushHoldDamping=0.7f,kPushStep=1.0f/60;
inline constexpr std::uint32_t kPushMaxSteps=8;
inline constexpr float kPushAngle=0.9f,kPushMaxAngle=1.3f,kPushBowSeconds=0.06f,kPushBowMax=40,kPushStill=0.55f,kPushSpeedFull=300;
inline constexpr float kPlantPushShare=0.6f;
inline constexpr float kPlantBrushShare=0.8f,kPlantBrushReach=40,kPlantRustleRate=4,kPlantRustleMost=1.5f;
inline constexpr float kPlantEaseDown=5,kPlantEaseUp=2.2f,kPlantEaseDamping=0.45f,kPlantEaseStale=0.25f,kPlantTapShare=0.5f,kPlantTapReach=24;
struct PushBox {
    float minExtent[2]{},maxExtent[2]{};std::uint32_t indexStart{},indexEnd{};
    float velocity[2]{};float groundZ{},widthScale{1},footprintCap{28},strength{};
};
static_assert(sizeof(PushBox)==48);
struct PushConstants {
    float posOffset[2]{};std::uint32_t windowTexel[2]{};
    std::int32_t shift[2]{};float timeDelta{};std::uint32_t boxCount{};
    std::uint32_t texels{kPushTexels};float cellSize{kPushCellSize};std::uint32_t reset{1},steps{1};
    float stiffness{},damping{},holdStiffness{},holdDamping{};
    float coupling{},angle{kPushAngle},maxAngle{kPushMaxAngle},reach{24};
    float bowSeconds{kPushBowSeconds},bowMax{kPushBowMax},minFootprint{10},height{kPushHeight};
    float speedFull{kPushSpeedFull},still{kPushStill},pad[2]{};
};
static_assert(sizeof(PushConstants)==112);
struct PushSpring {float stiffness{},damping{},holdStiffness{},holdDamping{},coupling{};};
inline PushSpring SpringFor(float wobble,float spread) {
    const float omega=6.2831853f*kPushFrequency,k=omega*omega,zeta=1.0f/(1.0f+3.5f*std::max(wobble,0.0f));
    const float hold=k*kPushHoldScale;
    return {k,2*zeta*omega,hold,2*kPushHoldDamping*std::sqrt(hold),std::max(spread,0.0f)*k};
}
struct PushWindow {std::int32_t windowMin[2]{};float posOffset[2]{},uvOrigin[2]{};};
inline PushWindow PushWindowAt(double eyeX,double eyeY) {
    PushWindow w;const double eye[2]{eyeX,eyeY},world=static_cast<double>(kPushTexels)*kPushCellSize;
    for(int axis=0;axis<2;++axis) {
        const auto cell=static_cast<std::int64_t>(std::llround(eye[axis]/kPushCellSize));
        w.windowMin[axis]=static_cast<std::int32_t>(cell-static_cast<std::int64_t>(kPushTexels/2));
        w.posOffset[axis]=static_cast<float>(static_cast<double>(w.windowMin[axis])*kPushCellSize-eye[axis]);
        const double u=eye[axis]/world;w.uvOrigin[axis]=static_cast<float>(u-std::floor(u));
    }
    return w;
}
inline std::uint32_t PushTexel(std::int64_t cell) {const auto n=static_cast<std::int64_t>(kPushTexels);return static_cast<std::uint32_t>(((cell%n)+n)%n);}
inline constexpr float PushReach() {return (static_cast<float>(kPushTexels/2)-2)*kPushCellSize;}
inline std::uint32_t PackTile(std::uint32_t x,std::uint32_t y,bool settle) {return x|(y<<8)|(settle?(1u<<16):0u);}
inline float FootprintRadius(float radius,float widthScale,float cap,float minimum) {
    const float low=std::max(minimum,2.0f),high=std::max(cap,low);
    return std::clamp(radius*widthScale,low,high);
}

struct Shape {float x{},y{},z{},radius{};};
struct Body {float groundZ{},motion[2]{},widthScale{1},footprintCap{28},lay{1};std::uint32_t first{},count{};float velocity[2]{};bool living{};std::uint32_t pushCount{};float push{1};};
struct Snapshot {
    std::vector<Body> bodies;std::vector<Shape> shapes;
    std::vector<Wave> waves;
    std::vector<Marks::Burn> burns;
    std::vector<Marks::Cut> cuts;
    float deltaSeconds{};float anchor[3]{};
    std::uint64_t id{};
};
struct Settings {
    float range=kDefaultRange,cellSize=kDefaultCellSize;
    float depth=-2;
    float recovery=150;
    float lay=1;
    float restingLay=0.35f;
    float wakeSpread=0.5f;
    float sway=3,swayCycles=2,swaySeconds=1.2f;
    float widthScale=1.5f,footprintCap=48,minFootprint=10,edgeSoftness=0.45f,shapeReach=48;
    float corpseWidthScale=1,corpseFootprintCap=64,scanSeconds=0.5f;
    bool corpses=true,items=true;
    float trailSeconds=20,trailHeight=0.5f,fatigueSeconds=5;
    float splay=16;
    float push=1,pushReach=24,pushWobble=1,pushSpread=0.5f;
    float mess=1;
    float plantEase=1;
    float landings=1,bluntSwings=1;
    bool blasts=true;float blastStrength=1;
    bool blastTrails=true;
    float shoutTrailHeight=0.1f;
    bool fire=true;
    bool cutting=true;
    float cutDepth=32;
    double HealSeconds() const {
        const double recover=kSettleRise/static_cast<double>(std::max(recovery,1.0f));
        return std::max({recover,static_cast<double>(swaySeconds),trailHeight<0.999f?static_cast<double>(trailSeconds)*4+1:0.0});
    }
    double WaveHealSeconds(bool trail=false) const {
        if(trail)return HealSeconds();
        return std::max(kSettleRise/static_cast<double>(std::max(recovery,1.0f)),static_cast<double>(swaySeconds))+0.5;
    }
    void SetWidth(float width) {widthScale=1.5f*width;footprintCap=48*width;minFootprint=10*width;corpseWidthScale=width;corpseFootprintCap=64*width;}
};

struct Extent {float minExtent[2]{},maxExtent[2]{};double healSeconds{};};
class Planner {
public:
    struct Plan {UpdateConstants update{};std::vector<std::uint32_t> tiles;};
    explicit Planner(const Layout& layout=LayoutFor(kDefaultRange,kDefaultCellSize)) {Configure(layout);}
    void Configure(const Layout& layout) {
        layout_=layout;side_=layout.TilesPerSide();
        const std::size_t count=static_cast<std::size_t>(side_)*side_;
        healUntil_.assign(count,0.0);healing_.assign(count,0);listed_.assign(count,0);active_.clear();frame_=0;haveCell_=false;
    }
    void Reset() {haveCell_=false;}
    Plan Next(double eyeX,double eyeY,const std::vector<Box>& boxes,float deltaSeconds,float healRate,double healSeconds,const std::vector<Extent>& extents={}) {
        Plan plan;NewFrame();
        const auto size=static_cast<std::int32_t>(layout_.texels);
        const auto cellX=static_cast<std::int32_t>(std::lround(eyeX/layout_.cellSize)),cellY=static_cast<std::int32_t>(std::lround(eyeY/layout_.cellSize));
        const bool reset=!haveCell_||std::abs(cell_[0]-cellX)>=size||std::abs(cell_[1]-cellY)>=size;
        auto& u=plan.update;
        u.posOffset[0]=static_cast<float>(cellX*static_cast<double>(layout_.cellSize)-eyeX);
        u.posOffset[1]=static_cast<float>(cellY*static_cast<double>(layout_.cellSize)-eyeY);
        u.arrayOrigin[0]=WrapCell(cellX-size/2);u.arrayOrigin[1]=WrapCell(cellY-size/2);
        u.timeDelta=deltaSeconds;u.healRate=healRate;
        u.boxCount=static_cast<std::uint32_t>(std::min<std::size_t>(boxes.size(),kMaxBoxes));
        u.texels=layout_.texels;u.cellSize=layout_.cellSize;
        clock_+=std::max(deltaSeconds,0.0f);
        if(reset) {
            u.validMargin[0]=u.validMargin[1]=size;
            std::fill(healUntil_.begin(),healUntil_.end(),0.0);std::fill(healing_.begin(),healing_.end(),std::uint8_t{0});active_.clear();
            for(std::uint32_t tile=0;tile<side_*side_;++tile)Add(plan,tile,false);
        } else {u.validMargin[0]=cell_[0]-cellX;u.validMargin[1]=cell_[1]-cellY;}
        auto press=[&](const float (&low)[2],const float (&high)[2],double heal) {
            const auto minX=Clamp(FloorCell(eyeX+low[0])-1,cellX),maxX=Clamp(FloorCell(eyeX+high[0])+1,cellX);
            const auto minY=Clamp(FloorCell(eyeY+low[1])-1,cellY),maxY=Clamp(FloorCell(eyeY+high[1])+1,cellY);
            for(auto ty=FloorDiv(minY,kTileCells);ty<=FloorDiv(maxY,kTileCells);++ty)for(auto tx=FloorDiv(minX,kTileCells);tx<=FloorDiv(maxX,kTileCells);++tx) {
                const auto tile=TileIndex(tx,ty);Add(plan,tile,false);
                if(heal>0) {healUntil_[tile]=std::max(healUntil_[tile],clock_+heal);if(!healing_[tile]) {healing_[tile]=1;active_.push_back(tile);}}
            }
        };
        for(std::size_t i=0;i<u.boxCount;++i)press(boxes[i].minExtent,boxes[i].maxExtent,healSeconds);
        for(const auto& extent:extents)press(extent.minExtent,extent.maxExtent,extent.healSeconds);
        std::size_t kept=0;
        for(const auto tile:active_) {
            if(healUntil_[tile]>clock_) {Add(plan,tile,false);active_[kept++]=tile;}
            else {Add(plan,tile,true);healing_[tile]=0;}
        }
        active_.resize(kept);
        if(!reset) {Strip(plan,cell_[0],cellX,true);Strip(plan,cell_[1],cellY,false);}
        haveCell_=true;cell_[0]=cellX;cell_[1]=cellY;
        return plan;
    }
    std::size_t Healing() const {return active_.size();}
private:
    std::uint32_t WrapCell(std::int64_t value) const {const auto size=static_cast<std::int64_t>(layout_.texels);return static_cast<std::uint32_t>(((value%size)+size)%size);}
    std::int64_t FloorCell(double world) const {return static_cast<std::int64_t>(std::floor(world/layout_.cellSize));}
    static std::int64_t FloorDiv(std::int64_t value,std::int64_t divisor) {return value>=0?value/divisor:-((-value+divisor-1)/divisor);}
    std::int64_t Clamp(std::int64_t cell,std::int64_t centre) const {const auto half=static_cast<std::int64_t>(layout_.texels)/2;return std::clamp(cell,centre-half,centre+half-1);}
    std::uint32_t TileIndex(std::int64_t tileX,std::int64_t tileY) const {
        const auto side=static_cast<std::int64_t>(side_);
        return static_cast<std::uint32_t>(((tileX%side)+side)%side)+static_cast<std::uint32_t>(((tileY%side)+side)%side)*side_;
    }
    void NewFrame() {if(++frame_==0) {std::fill(listed_.begin(),listed_.end(),0u);frame_=1;}}
    void Add(Plan& plan,std::uint32_t tile,bool settle) {
        if(listed_[tile]==frame_)return;
        listed_[tile]=frame_;plan.tiles.push_back(PackTile(tile%side_,tile/side_,settle));
    }
    void Strip(Plan& plan,std::int32_t from,std::int32_t to,bool columns) {
        if(from==to)return;
        const auto half=static_cast<std::int64_t>(layout_.texels)/2;
        const auto first=to>from?std::int64_t{from}+half:std::int64_t{to}-half;
        const auto last=to>from?std::int64_t{to}+half-1:std::int64_t{from}-half-1;
        for(auto t=FloorDiv(first,kTileCells);t<=FloorDiv(last,kTileCells);++t)
            for(std::int64_t other=0;other<static_cast<std::int64_t>(side_);++other)Add(plan,columns?TileIndex(t,other):TileIndex(other,t),false);
    }
    Layout layout_{};std::uint32_t side_{};bool haveCell_{};std::int32_t cell_[2]{};double clock_{};
    std::vector<double> healUntil_;std::vector<std::uint8_t> healing_;std::vector<std::uint32_t> active_,listed_;std::uint32_t frame_{};
};
}
