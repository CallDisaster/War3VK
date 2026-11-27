#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"
#include <cmath>
#include <cstdio>
#include <stdexcept>
using namespace warvk::cinema;

int main(int argc,char** argv){
  try{
    Config c;c.rayDirect=true;
    c.source=parseJson(R"({"sun":{"elevationDeg":-1,"shadowElevationDeg":65},
      "fire0":{"position":[1,2,3],"color":[1,0.25,0.125],"intensity":8,"radius":2,"range":44,
               "flicker":0.3,"frequencyHz":3,"phase":0.25}})");
    c.timeline=parseJson(R"([{"t":0,"fire3":{"intensity":0,"position":[1,2,3]}},
                              {"t":2,"fire3":{"intensity":16,"position":[5,6,7]}}])");
    if(decodeLook(parseJson(R"({"fire0":"unused"})"),false).fires)throw std::runtime_error("off path constructed lights");
    auto f=Timeline(c).evaluate(1);
    if(f.u.sun.z>=0 || f.shadowElevation!=65)throw std::runtime_error("signed sun and legacy override");
    auto a=f.fires.value()[0];auto b=f.fires.value()[3];
    if(a.positionRadius.z!=3 || a.positionRadius.w!=2 || a.colorIntensity.w!=8 || a.range!=44 ||
       a.frequency!=3 || a.phase!=.25f || a.flicker!=.3f || a.colorIntensity.y!=.25f)
      throw std::runtime_error("fire schema");
    if(argc>1 && std::string(argv[1])=="lost-track")b=f.fires.value()[2];
    if(b.positionRadius.x!=3 || b.colorIntensity.w!=8 || f.fires.value()[1].colorIntensity.w || f.fires.value()[2].colorIntensity.w)
      throw std::runtime_error("sparse fourth light timeline");
    bool bad=false;try{decodeLook(parseJson(R"({"fire2":{"color":[1,-1,1]}})"),true);}catch(const std::runtime_error&){bad=true;}
    if(!bad)throw std::runtime_error("invalid radiance accepted");
    return 0;
  }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
