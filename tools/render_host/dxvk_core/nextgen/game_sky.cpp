#include "game_sky.h"
#include <warvk_game_sky.h>
#include <warvk_game_sky_bank.h>
#include <warvk_catalog_exposure.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace warvk::cinema {
using dxvk::war3::gamesky::Options;

// The switch lives in <game>\WarVK\settings.ini. The restricted sandbox token
// cannot reopen the game by PID (SKY2 in-game runs of 11-26 never enabled), so
// read the image path through the peer handle the host already holds (it has
// PROCESS_QUERY_LIMITED_INFORMATION on both the adopt and open paths), then
// fall back to the host's own <game>\WarVK\x64\.. folder.
Options GameSky::forGame(void* gameProcess,uint32_t pid) {
  std::vector<fs::path> candidates;
  static wchar_t path[32768];
  DWORD chars=DWORD(std::size(path));
  HANDLE process=static_cast<HANDLE>(gameProcess);
  bool owned=false;
  if (!process && pid) {
    process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    owned=process!=nullptr;
  }
  if (process && QueryFullProcessImageNameW(process,0,path,&chars))
    candidates.push_back(fs::path(std::wstring(path,chars)).parent_path()/L"WarVK"/L"settings.ini");
  else
    std::fprintf(stderr,"WarVK physical sky: game image path unavailable Win32=%lu\n",GetLastError());
  if (owned) CloseHandle(process);
  chars=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
  if (chars && chars<std::size(path))
    candidates.push_back(fs::path(std::wstring(path,chars)).parent_path().parent_path()/L"settings.ini");
  for (const auto& candidate:candidates) {
    std::error_code error;
    if (!fs::is_regular_file(candidate,error)) continue;
    const auto options=dxvk::war3::gamesky::load(candidate);
    std::fprintf(stderr,"WarVK physical sky options enabled=%d clouds=%d volumetric=%d source=%ls\n",
      int(options.enabled),int(options.clouds),int(options.volumetric),candidate.c_str());
    return options;
  }
  std::fprintf(stderr,"WarVK physical sky options: no settings.ini among %zu candidates\n",candidates.size());
  return {};
}

GameSky::GameSky(const Rc<DxvkDevice>& device,const Rc<DxvkContext>& context,bool withClouds,bool cloudSea)
: gpu(device,context),sky(withClouds),look(decodeLook(parseJson(R"({
  "atmosphere":{"model":"spectral","baseAltitudeKm":3.5325,"worldToKmScale":0.000025},
  "sun":{"angularRadiusDeg":0.44},"moon":{"intensity":0},"stars":{"intensity":0},
  "clouds":{"enabled":true,"baseZ":-3940,"topZ":-1540,"coverage":0.84,"density":1.55,
            "noiseScale":0.00008,"windSpeedXY":[13,4.2],"primarySteps":48,"lightSteps":6,
            "cirrusCoverage":0.67,"cirrusIntensity":1.2,"cirrusAltitudeZ":2850,
            "terrainSoftFadeDist":190,"warmScatterTint":[1.0,0.363,0.0708],
            "warmScatterDepthStrength":1.657,"deepShadowTint":[0.0478,0.0251,0.012],
            "ambientSkyBounce":0.341,"gForward":0.81,"gBack":-0.25,"silverLiningIntensity":2.142}
})"))) {
  if (withClouds) clouds=std::make_unique<VolumetricCloudsPass>();
  sea.x=cloudSea?1.f:0.f;
  if (const auto seaText=_wgetenv(L"WARVK_GAME_SKY_SEA")) {
    float v[3]={sea.y,sea.z,sea.w};
    if (swscanf(seaText,L"%f,%f,%f",&v[0],&v[1],&v[2])>=1) {sea.y=v[0];sea.z=v[1];sea.w=v[2];}
  }
  sea.w=std::max(sea.w,1.f);
  if (const auto bankText=_wgetenv(L"WARVK_GAME_SKY_BANK")) {
    float v[3]={1.f/bankLook.x,bankLook.y,bankLook.z};
    if (swscanf(bankText,L"%f,%f,%f",&v[0],&v[1],&v[2])>=1 && v[0]>=1.f)
      bankLook={1.f/v[0],std::max(v[1],0.f),v[2],0.f};
  }
  // Keep the scene in the film's reference radiance units until display resolve.
  look.spectral->camera.x=1.f/1228.8f;
  const auto timing=_wgetenv(L"WARVK_GAME_SKY_TIMERS");
  measured=timing && std::wstring_view(timing)==L"1";
  if (measured) {
    uint32_t count=0;
    auto fn=device->vki()->vkGetPhysicalDeviceQueueFamilyProperties;
    fn(device->adapter()->handle(),&count,nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    fn(device->adapter()->handle(),&count,families.data());
    const auto bits=families.at(device->queues().graphics.queueFamily).timestampValidBits;
    if (bits && bits<=64) timestampMask=UINT64_MAX>>(64-bits);
  }
  // Dev-only look override "evBias,core,veil,horizon" for sweeps; the product
  // defaults live in game_sky.h.
  if (const auto tuneText=_wgetenv(L"WARVK_GAME_SKY_TUNE")) {
    float v[4]={tune.x,tune.y,tune.z,tune.w};
    if (swscanf(tuneText,L"%f,%f,%f,%f",&v[0],&v[1],&v[2],&v[3])>=1) tune={v[0],v[1],v[2],v[3]};
  }
  std::fprintf(stderr,"WarVK physical sky enabled volumetric=%d sea=%d timestamps=%d tune=%.3f,%.4f,%.4f,%.3f sea=%.2f,%.2f,%.0f bank=%.0f,%.0f,%.2f\n",
    withClouds,int(cloudSea),int(timestampMask!=0),tune.x,tune.y,tune.z,tune.w,sea.y,sea.z,sea.w,
    1.f/bankLook.x,bankLook.y,bankLook.z);
}

GameSky::~GameSky() {
  std::fprintf(stderr,"WarVK physical sky final frames=%llu stage0_skipped=%llu\n",
      (unsigned long long)frames,(unsigned long long)skipped);
}

GameSky::Sample* GameSky::nextSample() {
  if (!timestampMask) return nullptr;
  auto& s=samples[frames%samples.size()];
  if (s.frame) {
    uint64_t t[4];
    for (size_t i=0;i<4;++i) {
      DxvkQueryData data{};
      if (s.stamps[i]->getData(data)!=DxvkGpuQueryStatus::Available) return nullptr;
      t[i]=data.timestamp.time;
    }
    const double period=gpu.device->properties().core.properties.limits.timestampPeriod*1.e-6;
    auto ms=[&](size_t i){return ((t[i+1]-t[i])&timestampMask)*period;};
    std::fprintf(stderr,"game_sky_gpu frame=%llu sky_ms=%.6f clouds_ms=%.6f skipped_total=%llu\n",
      (unsigned long long)s.frame,ms(0)+ms(2),clouds?ms(1):0.,(unsigned long long)skipped);
  } else {
    for (auto& q:s.stamps) q=gpu.device->createGpuQuery(VK_QUERY_TYPE_TIMESTAMP,0,0);
  }
  s.frame=frames;
  return &s;
}

void GameSky::draw(const Rc<DxvkImageView>& color,const Rc<DxvkImageView>& depth,
                   const game_scene::Camera& camera,const game_scene::Lighting& light,
                   const game_scene::FogVolumes* fog,bool volumetricLight,uint64_t epoch) {
  if (!setSkyCamera(look.u,camera,false)) return;
  const auto& dir=light.sunDirection;
  const float length=std::hypot(dir[0],dir[1],dir[2]);
  if (!(length>1.e-8f)) return;
  if (map!=epoch && clouds) clouds->invalidate();
  map=epoch;
  ++frames;
  auto sample=nextSample();
  auto stamp=[&](size_t i) {if (sample) gpu.ctx->writeTimestamp(sample->stamps[i]);};
  stamp(0);
  auto& f=look.u;
  f.sun={-dir[0]/length,-dir[1]/length,-dir[2]/length,f.sun.w};
  // The spectral LUTs rebuild on any sun change, and War3's day cycle moves the
  // sun a little every frame (sky p50 0.61 ms against 0.09 held, 11-27). The
  // LUTs follow the sun once it drifts 0.05 degrees; the disc and glare below
  // keep the exact direction.
  const Vector4 exactSun=f.sun;
  const float dx=exactSun.x-lutSun.x, dy=exactSun.y-lutSun.y, dz=exactSun.z-lutSun.z;
  if (lutSun.w<0.f || dx*dx+dy*dy+dz*dz>7.6e-7f) lutSun=exactSun;
  f.sun=lutSun;
  // Same for the eye height (a scrolling camera follows the ground): 200 units
  // is 5 m at the Sonne scale, far below what the sky view LUT resolves.
  const float exactEyeZ=f.eyeTime.z;
  if (lutSun.w<0.f || !(std::abs(exactEyeZ-lutEyeZ)<=200.f)) lutEyeZ=exactEyeZ;
  f.eyeTime.z=lutEyeZ;
  f.eyeTime.w=std::chrono::duration<float>(std::chrono::steady_clock::now()-start).count();
  f.sunTint={1,1,1,120000.f*look.spectral->camera.x};
  f.aerial.w=1.f;
  gpu.uniform(0,&f,sizeof(f));
  sky.update(gpu,f,false,&*look.spectral,nullptr,nullptr,nullptr,true);
  // Only the LUTs see the held values; clouds, disc and glare use the exact ones.
  f.sun=exactSun;
  f.eyeTime.z=exactEyeZ;
  gpu.uniform(0,&f,sizeof(f));
  if (!meter.image) meter=gpu.image({1,1,1},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
  gpu.sample(1,sky.absoluteSky().sampled);
  gpu.store(8,meter);
  const CatalogSettings photographic;
  const Vector4 law[3]={look.exposureLaw,photographic.nightLaw,{photographic.nightJoinWidth,0,0,0}};
  gpu.uniform(3,law,sizeof(law));
  gpu.dispatch(gpu.shaders.get("warvk_catalog_exposure.comp",warvk_catalog_exposure,std::size(warvk_catalog_exposure)),{1,1,1});
  gpu.snapshot(gpu.sceneDepth,depth->image());
  stamp(1);
  if (clouds) clouds->run(gpu,look,sky,color,false);
  stamp(2);
  // A map's warm sun colour lights War3's terrain; the spectral air already
  // reddens a low sun, so the sky takes the colour's luminance and about a third
  // of its hue. Multiplying it in whole turned the in-game dawn peach (11-27).
  const float* c=light.sunColor.data();
  const float luma=std::max(.2126f*c[0]+.7152f*c[1]+.0722f*c[2],1.e-4f);
  constexpr float hue=.35f;
  // The map's cloud bank, drawn as the sea over its terrain (clouds switch only).
  using dxvk::war3::gamesky::CloudBank;
  const CloudBank now=sea.x>.5f && fog?dxvk::war3::gamesky::cloudBank(*fog,volumetricLight):CloudBank{};
  if (now.present!=bank.present || now.top!=bank.top || now.cover!=bank.cover || now.halfX!=bank.halfX)
    std::fprintf(stderr,"WarVK physical sky cloud bank present=%d top=%.1f cover=%.3f feather=%.3f at=%.0f,%.0f half=%.0f,%.0f\n",
      int(now.present),now.top,now.cover,now.feather,now.x,now.y,now.halfX,now.halfY);
  bank=now;
  // The billow field, baked the first time a bank shows and after a shader reload.
  if (bank.present && bankFieldVersion!=gpu.shaders.revision()) {
    if (!bankField.image)
      bankField=gpu.image({1026,1026,1},VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
    gpu.store(8,bankField);
    gpu.dispatch(gpu.shaders.get("warvk_game_sky_bank.comp",warvk_game_sky_bank,std::size(warvk_game_sky_bank)),{129,129,1});
    bankFieldVersion=gpu.shaders.revision();
  }
  const Vector4 gain[6]={{luma*(1.f-hue)+c[0]*hue,luma*(1.f-hue)+c[1]*hue,luma*(1.f-hue)+c[2]*hue,
                          light.sunEnabled?light.sunIntensity:0.f},tune,sea,
                         {bank.present?1.f:0.f,bank.top,bank.cover,bank.feather},
                         {bank.x,bank.y,bank.halfX,bank.halfY},bankLook};
  gpu.uniform(1,gain,sizeof(gain));
  gpu.sample(2,gpu.sceneDepth.sampled);
  gpu.sample(3,meter.sampled);
  gpu.sample(4,sky.transmittanceLutView());
  gpu.sample(5,bankField.image?bankField.sampled:sky.skyViewLutView());
  gpu.sample(6,sky.skyViewLutView());
  gpu.sample(7,clouds?clouds->resolvedLight(look.fullRes):sky.skyViewLutView());
  f.cloudPhase.w=clouds?1.f:0.f;
  gpu.uniform(0,&f,sizeof(f));
  // Sky pixels are written whole (alpha 1); the bank's sea lies over terrain
  // pixels with its cover as alpha.
  DxvkBlendMode over{};
  over.setBlendEnable(true);
  over.setColorOp(VK_BLEND_FACTOR_SRC_ALPHA,VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,VK_BLEND_OP_ADD);
  over.setAlphaOp(VK_BLEND_FACTOR_ONE,VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,VK_BLEND_OP_ADD);
  over.setWriteMask(0xf);
  gpu.fullscreen(gpu.shaders.get("warvk_game_sky.frag",warvk_game_sky,std::size(warvk_game_sky)),color,&over);
  gpu.afterExternalWrites();
  stamp(3);
  if (frames==1 || frames%300==0)
    std::fprintf(stderr,"WarVK physical sky frames=%llu stage0_skipped=%llu sun_z=%.5f\n",
      (unsigned long long)frames,(unsigned long long)skipped,f.sun.z);
}
}
