// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
template<class Location> bool IsCityLocation(const Location* location) {
    for(unsigned depth=0;location&&depth<32;++depth) {
        if(location->HasKeywordString("LocTypeCity"))return true;
        location=location->parentLoc;
    }
    return false;
}
template<class World> bool IsCityWorld(const World* world) {return world&&world->parentWorld&&IsCityLocation(world->location);}
}
