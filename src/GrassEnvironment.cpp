// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include "GrassEnvironment.h"
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
namespace {
bool Usable(const RE::NiColor& c) {return std::isfinite(c.red)&&std::isfinite(c.green)&&std::isfinite(c.blue)&&c.red>=0&&c.green>=0&&c.blue>=0&&c.red+c.green+c.blue<30;}
void Copy(float* destination,const RE::NiColor& color) {destination[0]=color.red;destination[1]=color.green;destination[2]=color.blue;}
}
float RainShare() {
    auto* sky=RE::Sky::GetSingleton();if(!sky)return 0;
    const auto rainy=[](const RE::TESWeather* weather){return weather&&weather->data.flags.any(RE::TESWeather::WeatherDataFlag::kRainy)?1.0f:0.0f;};
    const float share=std::isfinite(sky->currentWeatherPct)?std::clamp(sky->currentWeatherPct,0.0f,1.0f):1.0f;
    return sky->lastWeather?rainy(sky->lastWeather)+(rainy(sky->currentWeather)-rainy(sky->lastWeather))*share:rainy(sky->currentWeather);
}
void ReadEnvironment(Constants& frame,bool useSkyLighting,bool useSkyFog,bool useGameFog,const FogValues* composite,SkyWind& wind,FogReading& fog) {
    fog={};
    if(composite&&composite->valid)fog.composite=*composite;
    const Constants fallback;
    std::copy_n(fallback.lightDirection,4,frame.lightDirection);std::copy_n(fallback.sunlight,4,frame.sunlight);std::copy_n(fallback.ambient,4,frame.ambient);
    frame.fogNear[3]=0;frame.fogFar[3]=1;wind={};
    auto* sky=RE::Sky::GetSingleton();if(!sky)return;
    if(useSkyLighting) {
        const auto& ambient=sky->skyColor[RE::TESWeather::ColorTypes::kAmbient];
        const auto& sun=sky->skyColor[RE::TESWeather::ColorTypes::kSunlight];
        if(Usable(ambient))Copy(frame.ambient,ambient);
        if(Usable(sun))Copy(frame.sunlight,sun);
        if(sky->sun&&sky->sun->light) {
            const auto direction=sky->sun->light->GetWorldDirection();
            const float length=std::sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z);
            if(std::isfinite(length)&&length>0.5f) {frame.lightDirection[0]=-direction.x/length;frame.lightDirection[1]=-direction.y/length;frame.lightDirection[2]=-direction.z/length;}
        }
    }
    if(std::isfinite(sky->windAngle)&&std::isfinite(sky->windSpeed))wind={true,std::clamp(sky->windSpeed,0.0f,1.0f),sky->windAngle};
    const auto& nearColor=sky->skyColor[RE::TESWeather::ColorTypes::kFogNear];
    const auto& farColor=sky->skyColor[RE::TESWeather::ColorTypes::kFogFar];
    if(std::isfinite(sky->fogNear)&&std::isfinite(sky->fogFar)&&sky->fogFar>sky->fogNear&&std::isfinite(sky->fogPower)&&std::isfinite(sky->fogClamp)&&Usable(nearColor)&&Usable(farColor)) {
        auto& w=fog.weather;w.valid=true;w.nearDistance=sky->fogNear;w.farDistance=sky->fogFar;w.power=sky->fogPower;w.clamp=sky->fogClamp;
        Copy(w.nearColor,nearColor);Copy(w.farColor,farColor);
    }
    if(sky->atmosphere&&sky->atmosphere->fog) {
        const auto& p=*sky->atmosphere->fog;
        fog.gameUnknown[0]=p.unk34;fog.gameUnknown[1]=p.unk80;
        if(std::isfinite(p.nearDistance)&&std::isfinite(p.farDistance)&&p.farDistance>p.nearDistance&&std::isfinite(p.power)&&p.power>0&&p.power<100&&
           std::isfinite(p.clamp)&&p.clamp>0&&p.clamp<=1.001f&&Usable(p.nearColor)&&Usable(p.farColor)) {
            auto& g=fog.game;g.valid=true;g.nearDistance=p.nearDistance;g.farDistance=p.farDistance;g.power=p.power;g.clamp=p.clamp;
            Copy(g.nearColor,p.nearColor);Copy(g.farColor,p.farColor);
        }
    }
    const FogValues* used=fog.weather.valid?&fog.weather:nullptr;
    if(useGameFog&&fog.composite.valid)used=&fog.composite;
    else if(useGameFog&&fog.game.valid)used=&fog.game;
    fog.used=!used?FogSource::None:used==&fog.composite?FogSource::Composite:used==&fog.game?FogSource::Property:FogSource::Weather;
    if(useSkyFog&&used) {
        frame.fog[0]=used->nearDistance;frame.fog[1]=used->farDistance;frame.fog[2]=std::max(used->power,0.01f);frame.fog[3]=std::clamp(used->clamp,0.0f,1.0f);
        std::copy_n(used->nearColor,3,frame.fogNear);std::copy_n(used->farColor,3,frame.fogFar);frame.fogNear[3]=1;frame.fogFar[3]=used->fade;
    }
}
bool ReadGameLight(GameLight& out) {
    auto* sky=RE::Sky::GetSingleton();auto* images=RE::ImageSpaceManager::GetSingleton();
    if(!sky||!sky->sun||!sky->sun->light||!images)return false;
    const auto& light=sky->sun->light->GetLightRuntimeData();
    const float scale=images->GetImageSpaceData().baseData.hdr.sunlightScale;
    if(!Usable(light.diffuse)||!std::isfinite(light.fade)||light.fade<0||light.fade>100||!std::isfinite(scale)||scale<0||scale>100)return false;
    Copy(out.diffuse,light.diffuse);out.fade=light.fade;out.sunlightScale=scale;
    for(unsigned c=0;c<3;++c)out.sun[c]=out.diffuse[c]*light.fade*scale;
    out.sun[3]=0;
    const auto& transform=RE::BSShaderManager::State::GetSingleton().directionalAmbientTransform;
    const float constant[3]{transform.translate.x,transform.translate.y,transform.translate.z};
    for(unsigned c=0;c<3;++c) {
        for(unsigned axis=0;axis<3;++axis)out.ambient[c][axis]=transform.rotate.entry[c][axis];
        out.ambient[c][3]=constant[c];
        for(const float v:out.ambient[c])if(!std::isfinite(v)||std::abs(v)>100)return false;
    }
    return true;
}
}
