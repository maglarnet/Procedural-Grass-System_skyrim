// SPDX-License-Identifier: GPL-3.0-only
#include "SettingsMenu.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <utility>
namespace NMN::Grass::SettingsMenu {
namespace {
struct Vec4 {float x,y,z,w;};
struct Framework {
    void(*addSectionItem)(const char* path,void(__stdcall* render)()){};
    bool(*checkbox)(const char* label,bool* value){};
    bool(*sliderFloat)(const char* label,float* value,float least,float most,const char* format,int flags){};
    bool(*combo)(const char* label,int* current,const char* const items[],int count,int popupRows){};
    bool(*deactivatedAfterEdit)(){};
    void(*text)(const char* text,const char* end){};
    void(*textDisabled)(const char* format,...){};
    void(*textColored)(Vec4 colour,const char* format,...){};
    void(*setItemTooltip)(const char* format,...){};
    bool(*collapsingHeader)(const char* label,int flags){};
    void(*sameLine)(float offset,float spacing){};
    void(*alignTextToFramePadding)(){};
    void(*setNextItemWidth)(float width){};
    bool(*smallButton)(const char* label){};
    void(*beginDisabled)(bool disabled){};
    void(*endDisabled)(){};
    void(*pushID)(const char* id){};
    void(*popID)(){};
    float(*fontSize)(){};
    void(*spacing)(){};
    void(*pushTextWrapPos)(float x){};
    void(*popTextWrapPos)(){};
} ui;
constexpr int kDefaultOpen=1<<5;
constexpr Vec4 kTitle{0.62f,0.82f,0.45f,1};
std::mutex lock;Values shown;std::vector<Change> changes;Names names;bool named{},seen{};
std::string version;
float em=16;
float ControlColumn() {return 9.5f*em;}
float SliderWidth() {return 12*em;}
float ListWidth() {return 15.6f*em;}
void Wrapped(const char* text) {ui.pushTextWrapPos(0);ui.textDisabled("%s",text);ui.popTextWrapPos();}
void Label(const char* label,const char* note) {
    ui.alignTextToFramePadding();ui.text(label,nullptr);
    if(note)ui.setItemTooltip("%s",note);
    ui.sameLine(ControlColumn(),-1);
}
void Slider(const char* label,const char* key,float& value,float least,float most,float standard,const char* note) {
    ui.pushID(key);
    Label(label,note);
    ui.setNextItemWidth(SliderWidth());
    if(ui.sliderFloat("##value",&value,least,most,"%.2f",0))changes.push_back({key,value,false});
    if(ui.deactivatedAfterEdit())changes.push_back({key,value,true});
    ui.setItemTooltip("%s",note);
    ui.sameLine(0,-1);
    const bool standing=std::abs(value-standard)<0.005f;
    ui.beginDisabled(standing);
    if(ui.smallButton("Reset")) {value=standard;changes.push_back({key,value,true});}
    ui.endDisabled();
    if(!standing)ui.setItemTooltip("Back to %.2f, as the mod comes",static_cast<double>(standard));
    ui.popID();
}
void Switch(const char* label,const char* key,bool& value,const char* note) {
    ui.pushID(key);
    Label(label,note);
    if(ui.checkbox("##value",&value))changes.push_back({key,value?1.0f:0.0f,true});
    ui.setItemTooltip("%s",note);
    ui.popID();
}
bool Pick(const char* label,const char* id,std::string& value,const std::vector<std::string>& list,const char* none,const std::string& lost,const char* note) {
    const auto same=[](const std::string& a,const std::string& b){return _stricmp(a.c_str(),b.c_str())==0;};
    std::vector<const char*> items{none};int current=value.empty()?0:-1;
    for(const auto& name:list) {if(same(name,value))current=static_cast<int>(items.size());items.push_back(name.c_str());}
    if(current<0) {current=static_cast<int>(items.size());items.push_back(lost.c_str());}
    const int before=current;bool picked=false;
    ui.pushID(id);
    Label(label,note);
    ui.setNextItemWidth(ListWidth());
    if(ui.combo("##value",&current,items.data(),static_cast<int>(items.size()),-1)&&current!=before&&current>=0&&current<=static_cast<int>(list.size())) {
        value=current==0?std::string{}:list[static_cast<std::size_t>(current)-1];picked=true;
    }
    ui.setItemTooltip("%s",note);
    ui.popID();
    return picked;
}
std::string NotFound(const std::string& value) {return value+(named?" (not found)":"");}
void NameList(const char* label,const char* key,std::string& value,const std::vector<std::string>& list,const char* none,const char* note) {
    if(Pick(label,key,value,list,none,NotFound(value),note))changes.push_back({key,0,true,value});
}
void AreaLists() {
    constexpr const char* none="As the grass mod";
    constexpr const char* note="The grass of this area alone, over the grass mod chosen above. Each file in the area's folder (NMN_GrassSystem\\Areas) is a style. The grass grows again after a change, which takes a few seconds.";
    if(names.areas.empty()&&shown.areas.empty()) {
        if(named)Wrapped("No styles for single areas are installed (NMN_GrassSystem\\Areas: a folder for each area, a file in it for each style).");
        return;
    }
    const auto before=shown.areas;
    if(!names.areas.empty()) {
        const auto every=EveryStyle(names.areas);const std::string mixed="Each area its own";
        auto value=ChosenEverywhere(shown.areas,names.areas).value_or(mixed);
        if(Pick("All areas","NMN_AreaStyles",value,every,none,mixed,"One style for every area that has it; the areas that have no such style grow as the grass mod. Then change single areas below."))
            shown.areas=ChooseEverywhere(names.areas,value);
    }
    auto rows=names.areas;
    for(const auto& c:shown.areas)if(std::none_of(rows.begin(),rows.end(),[&](const AreaStyles& r){return _stricmp(r.area.c_str(),c.area.c_str())==0;}))rows.push_back({c.area,{}});
    for(const auto& row:rows) {
        auto value=StyleIn(shown.areas,row.area);const auto id="NMN_AreaStyles "+row.area;
        if(Pick(row.area.c_str(),id.c_str(),value,row.styles,none,NotFound(value),note))shown.areas=WithStyle(shown.areas,row.area,value);
    }
    if(shown.areas!=before)changes.push_back({"NMN_AreaStyles",0,true,AreaChoicesText(shown.areas)});
}
bool Section(const char* title,bool open=true) {ui.spacing();return ui.collapsingHeader(title,open?kDefaultOpen:0);}
void __stdcall Render() {
    std::scoped_lock guard(lock);seen=true;
    em=ui.fontSize();
    if(!(em>4&&em<200))em=16;
    ui.textColored(kTitle,"%s","NMN Grass System");ui.sameLine(0,-1);ui.textDisabled("%s",version.c_str());
    Wrapped("Point at a setting to read what it does. A slider is saved to NMN_GrassSystem.ini when you let it go; Reset puts it back as the mod comes.");
    if(Section("Grass")) {
        Switch("Draw grass","NMN_Enabled",shown.grass,"Off hides all of this mod's grass and plants, near and far.");
        Slider("Least wind","NMN_WindLeast",shown.leastWind,0,1,0.15f,"0 lets calm weather stand still, 1 is always a storm. Moves the plants and distant trees too.");
        Slider("Blood","NMN_BloodAmount",shown.blood,0,3,1,"How much blood fights leave on the grass; 0 is none. It dries, fades, and washes off in rain.");
    }
    if(Section("Colour and light")) {
        Slider("Brightness","NMN_Brightness",shown.brightness,0,4,1,"1 is the grass as designed. Plants made from other mods' textures keep their own.");
        Slider("Saturation","NMN_Saturation",shown.saturation,0,2,1,"How strong the grass's colours are: 1 as designed, 0 grey, 2 twice as vivid. Some ENB and Community Shaders presets leave the grass too bland or too strong beside the rest of the scene: set it for yours. Plants made from other mods' textures have their own slider, below.");
        Slider("Texture saturation","NMN_TextureSaturation",shown.textureSaturation,0,2,1,"The same for plants drawn with other mods' textures (textured plants and mesh plants), to bring them in tune with the grass: 1 as their textures are, 0 grey, 2 twice as vivid.");
        Slider("Ambient light","NMN_AmbientStrength",shown.ambient,0,2,1,"The sky's light on the grass: higher lifts the shaded side.");
    }
    if(Section("Shine")) {
        Slider("Shine","NMN_GrassSpecular",shown.specular,0,4,1,"The sun's and the sky's highlight on the grass and plants, a leaf's waxy shine: 0 none, 1 as a real leaf.");
        Slider("Roughness, dry","NMN_GrassRoughness",shown.roughness,0.02f,1,0.45f,"How rough the leaves are dry: lower gives a smaller, brighter highlight, 1 is matt.");
        Slider("Roughness, wet","NMN_WetRoughness",shown.wetRoughness,0.02f,1,0.15f,"How rough rain's film leaves them, the same way: lower is glossier.");
    }
    if(Section("Which grass grows")) {
        NameList("Grass mod","NMN_GrassRules",shown.preset,names.presets,"None (GrassRules.ini)","Which grass mod (rules preset) decides what grows on which ground: GrassOfSkyrim_GrassRules.ini, beside GrassRules.ini, shows here as GrassOfSkyrim and brings its own files for the seasons. The grass grows again after a change, which takes a few seconds.");
        static constexpr const char* seasons[]{"Automatic","Winter","Spring","Summer","Autumn","None (the same rules all year)"};
        ui.pushID("NMN_Season");
        Label("Season","Which season's rules file is used: Automatic follows Seasons of Skyrim when it is installed, else the game's calendar.");
        ui.setNextItemWidth(ListWidth());
        if(ui.combo("##value",&shown.season,seasons,static_cast<int>(std::size(seasons)),-1))changes.push_back({"NMN_Season",static_cast<float>(shown.season),true});
        ui.popID();
        Wrapped(shown.rules.c_str());
        ui.spacing();
        AreaLists();
    }
    if(Section("Distant trees")) {
        Switch("Draw tree LOD","NMN_TreeCards",shown.trees,"Off leaves distant trees to DynDOLOD or the game. The first time it is switched on, the trees take a minute or two to appear.");
    }
    if(Section("Making grass rules",false)) {
        constexpr const char* note="Reads the rules, looks, plants and their textures again now. Saved files show by themselves within a second; a repainted texture needs Reload.";
        Wrapped("Setup: in NMN_GrassSystem.ini set NMN_WorkFolder to your grass mod's own folder (under MO2: mods\\<your mod>). Then what you save there shows in game without a restart.");
        ui.pushID("NMN_Reload");
        Label("Looks and plants",note);
        if(ui.smallButton("Reload"))changes.push_back({"NMN_Reload",0,true});
        ui.setItemTooltip("%s",note);
        ui.popID();
        Wrapped(shown.work.c_str());
        if(!shown.reloaded.empty())Wrapped(shown.reloaded.c_str());
    }
}
}
bool Register(std::string& why,std::string shownVersion) {
    const auto module=GetModuleHandleW(L"SKSEMenuFramework");
    if(!module) {why="SKSE Menu Framework is not installed";return false;}
    const char* missing=nullptr;
    auto take=[&](auto& function,const char* name) {
        function=reinterpret_cast<std::remove_reference_t<decltype(function)>>(reinterpret_cast<void*>(GetProcAddress(module,name)));
        if(!function&&!missing)missing=name;
    };
    take(ui.addSectionItem,"AddSectionItem");take(ui.checkbox,"igCheckbox");take(ui.sliderFloat,"igSliderFloat");take(ui.combo,"igCombo_Str_arr");
    take(ui.deactivatedAfterEdit,"igIsItemDeactivatedAfterEdit");take(ui.text,"igTextUnformatted");take(ui.textDisabled,"igTextDisabled");
    take(ui.textColored,"igTextColored");take(ui.setItemTooltip,"igSetItemTooltip");take(ui.collapsingHeader,"igCollapsingHeader_TreeNodeFlags");
    take(ui.sameLine,"igSameLine");take(ui.alignTextToFramePadding,"igAlignTextToFramePadding");take(ui.setNextItemWidth,"igSetNextItemWidth");
    take(ui.smallButton,"igSmallButton");take(ui.beginDisabled,"igBeginDisabled");take(ui.endDisabled,"igEndDisabled");take(ui.pushID,"igPushID_Str");
    take(ui.popID,"igPopID");take(ui.fontSize,"igGetFontSize");take(ui.spacing,"igSpacing");
    take(ui.pushTextWrapPos,"igPushTextWrapPos");take(ui.popTextWrapPos,"igPopTextWrapPos");
    if(missing) {why=std::string("this version of SKSE Menu Framework has no ")+missing;return false;}
    version="v"+std::move(shownVersion);
    ui.addSectionItem("NMN Grass System/Settings",Render);
    return true;
}
void Show(const Values& values) {
    std::scoped_lock guard(lock);
    if(changes.empty()&&!(shown==values))shown=values;
}
void Offer(Names found) {std::scoped_lock guard(lock);names=std::move(found);named=true;}
bool Seen() {std::scoped_lock guard(lock);return std::exchange(seen,false);}
std::vector<Change> Take() {
    std::scoped_lock guard(lock);
    return std::exchange(changes,{});
}
}
