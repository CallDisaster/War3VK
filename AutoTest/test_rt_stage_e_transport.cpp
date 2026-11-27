#include "../tools/render_host/dxvk_core/nextgen/cinematic_director.h"
#include <iostream>
#include <stdexcept>
using namespace warvk::cinema;

static void require(bool valid,const char* reason){
  if(!valid)throw std::runtime_error(reason);
}

int main(){
  try{
    auto defaults=decodeLook(parseJson("{}"),true);
    require(defaults.term==0 && defaults.skyScale==1 && defaults.skySpecularScale==1 && defaults.bounceScale==1 &&
            defaults.ambientFloor==0 && defaults.silhouette==0,"physical defaults");
    for(int i=0;i<3;++i)
      require(defaults.keyTint[i]==1 && defaults.fillTint[i]==1,"gels must default to none");
    auto gelled=decodeLook(parseJson(R"({"lighting":{"keyTint":[1,2,4],"fillTint":[3,3,6]}})"),true);
    require(gelled.keyTint[1]==2 && gelled.keyTint[2]==4 && gelled.fillTint[0]==3 && gelled.fillTint[2]==6,"gels lost");
    auto unlit=decodeLook(parseJson(R"({"lighting":{"keyTint":[0,0,0],"fillTint":[0,0,0]}})"),false);
    require(unlit.keyTint[0]==1 && unlit.fillTint[0]==1,"disabled path consumed gels");
    require(defaults.coverageSamples==4 && !defaults.coverageEdgesOnly && defaults.coverageCenterWeight==0,"coverage defaults");
    auto point=decodeLook(parseJson(R"({"lighting":{"coverageSamples":1,"coverageEdgesOnly":false,"coverageCenterWeight":0}})"),true);
    require(point.coverageSamples==1 && !point.coverageEdgesOnly && point.coverageCenterWeight==0,"coverage settings lost");
    bool badCoverage=false;
    try{decodeLook(parseJson(R"({"lighting":{"coverageSamples":3}})"),true);}
    catch(const std::exception&){badCoverage=true;}
    require(badCoverage,"unsupported coverage accepted");
    auto ignored=decodeLook(parseJson(R"({"lighting":{"term":"invalid","samples":-1}})"),false);
    require(ignored.skySamples==defaults.skySamples,"disabled path consumed lighting keys");
    Config cfg;cfg.rayDirect=true;
    cfg.source=parseJson(R"({"lighting":{"term":"bounce","samples":2048,"shoulder":0.5}})");
    cfg.timeline=parseJson(R"([{"t":0,"lighting":{"skyScale":0,"skySpecularScale":3,"bounceScale":2}},
                               {"t":2,"lighting":{"skyScale":1,"skySpecularScale":5,"bounceScale":4}}])");
    auto animated=Timeline(cfg).evaluate(1);
    require(animated.term==5 && animated.skySamples==2048 && animated.shoulder==.5,
            "fixture reference/debug settings lost");
    require(animated.skyScale==.5 && animated.skySpecularScale==4 && animated.bounceScale==3,"light scale interpolation");
    bool rejected=false;
    try{decodeLook(parseJson(R"({"lighting":{"term":"misspelled"}})"),true);}
    catch(const std::exception&){rejected=true;}
    require(rejected,"unknown transport term accepted");
    std::cout<<"transport defaults, timeline, reference, invalid and disabled look passed\n";
  }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
