#include "nextgen_config.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace warvk::cinema {
namespace {
fs::path envPath(const wchar_t* name) {
  if (auto p = _wgetenv(name)) return fs::path(p);
  return {};
}
Vector4 direction(float elevation, float azimuth, float w) {
  constexpr float rad = 0.01745329252f;
  float e = elevation*rad, a = azimuth*rad;
  return {std::cos(e)*std::cos(a),std::cos(e)*std::sin(a),std::sin(e),w};
}
fs::file_time_type stamp(const fs::path& p) {
  std::error_code ec; return fs::last_write_time(p, ec);
}
}
float scalar(const Json& o,const char* k,float d,float lo,float hi) {
  double x = o.number(k,d);
  if (!(x >= lo && x <= hi)) throw std::runtime_error(std::string(k) + " outside supported range");
  return float(x);
}
Vector4 vector(const Json& o,const char* k,Vector4 d,unsigned n) {
  if (!o.has(k)) return d;
  const auto& a = o[k].as<Json::Array>();
  if (a.size() != n) throw std::runtime_error(std::string(k)+" invalid vector length");
  for (unsigned i = 0; i < n; ++i) {
    d[i] = float(a[i].as<double>());
    if (!std::isfinite(d[i])) throw std::runtime_error(std::string(k)+" non-finite component");
  }
  return d;
}
Look decodeLook(const Json& j,bool direct) {
  Look l; auto& u = l.u;
  for (auto group : {"sun","moon","stars","atmosphere","clouds","volumetric","grade","camera"})
    if (j.has(group)) j[group].as<Json::Object>();
  const auto &s=j["sun"], &m=j["moon"], &a=j["atmosphere"], &c=j["clouds"], &g=j["grade"], &v=j["volumetric"], &cam=j["camera"];
  if(direct && s.has("lightReferenceWorld")) l.lightReference=vector(s,"lightReferenceWorld",{});
  l.sunElevation=scalar(s,"elevationDeg",2.5,-90,90); l.sunAzimuth=scalar(s,"azimuthDeg",90,-36000,36000);
  l.sunTime=scalar(s,"timeOfDay",6+l.sunElevation/15,0,24);
  l.shadowElevation=scalar(s,"shadowElevationDeg",-1000,-1000,90);
  l.shadowStrength=scalar(s,"shadowStrength",-1,-1,1);
  l.legacySun=scalar(s,"legacyIntensity",-1,-1,4);
  u.sun=direction(l.sunElevation,l.sunAzimuth,scalar(s,"angularRadiusDeg",0.27f,0.01f,10)*0.01745329252f);
  u.sunTint=vector(s,"warmthTint",{1,0.96f,0.91f,scalar(s,"intensity",12,0,1000)});
  u.moon=direction(scalar(m,"elevationDeg",30,-90,90),scalar(m,"azimuthDeg",-80,-36000,36000),
                   scalar(m,"angularRadiusDeg",0.29f,0.01f,10)*0.01745329252f);
  u.night={scalar(m,"phase",0.8f,0,1),scalar(m,"intensity",0.8f,0,100),scalar(j["stars"],"intensity",1,0,100),scalar(m,"albedo",0.65f,0,1)};
  l.sky=a.flag("enabled",true);
  u.atmosphere={scalar(a,"rayleighScale",1,0,20),scalar(a,"mieScale",1,0,20),scalar(a,"mieAnisotropy",0.8f,-0.95f,0.95f),scalar(a,"ozoneScale",1,0,20)};
  u.altitude={scalar(a,"baseAltitudeKm",0.1f,-100,90),scalar(a,"seaLevelZ",0,-1e6,1e6),scalar(a,"worldToKmScale",0.001f,1e-8f,1),0};
  u.aerial={scalar(a,"aerialPerspectiveStrength",1,0,100),scalar(a,"aerialPerspectiveHeightFalloff",8,0.01f,200),scalar(a,"horizonWarmGlow",1,0,10),scalar(a,"skyThreshold",0.999995f,0.9f,1)};
  const auto model=a.str("model","stock");
  if(model=="spectral"){
    auto& sp=l.spectral.emplace();
    l.spectralMeter=a.flag("measure");
    const auto mode=a.str("exposureMode",a.has("exposureEV100")?"fixed":"illuminance");
    if(mode!="fixed" && mode!="illuminance")throw std::runtime_error("unknown spectral exposureMode");
    l.exposureLaw={scalar(a,"anchorEV100",9.977f,-8,30),scalar(a,"adaptationFraction",.5f,0,1),
                   scalar(a,"referenceIlluminanceLux",1006.5f,.000001f,200000),float(mode=="illuminance")};
    // Koschmieder meteorological range includes molecular extinction at 550 nm.
    float visibility=scalar(a,"visibilityKm",82.13f,1,330);
    float ray=scalar(a,"molecularDensity",1,.1f,3);
    float background=scalar(a,"backgroundAerosolPerKm",0,0,1);
    float trop=std::max(0.f,3.912023f/visibility-.013557f*ray-background);
    sp.air={scalar(a,"ozoneDU",300,0,700),trop,scalar(a,"aerosolHeightKm",2,.1f,12),
            scalar(a,"angstromExponent",1.3f,0,3)};
    sp.aerosol={scalar(a,"aerosolAlbedo",.95f,0,1),scalar(a,"aerosolG",.75f,-.9f,.95f),
      scalar(a,"stratosphericAOD",.005f,0,.3f),scalar(a,"stratosphericHeightKm",20,12,35)};
    float count=scalar(a,"spectralSamples",21,21,41);
    if(count!=21 && count!=41)throw std::runtime_error("spectralSamples must be 21 or 41");
    sp.layer={scalar(a,"stratosphericWidthKm",4,1,8),scalar(a,"groundAltitudeKm",0,0,8),
              scalar(a,"groundAlbedo",.8f,0,1),count};
    sp.camera={1.f/(1.2f*std::exp2(scalar(a,"exposureEV100",10,-4,22))),background,
               scalar(a,"nightFloorCdM2",0,0,1),ray};
    sp.profile={scalar(a,"rayleighHeightKm",8,3,15),scalar(a,"ozonePeakKm",25,15,35),
                scalar(a,"ozoneHalfWidthKm",15,5,15),0};
    const auto& fog=j["summitMist"];
    if(fog.flag("enabled")){
      auto& mist=l.mist.emplace();
      const auto& volumes=fog.list("volumes");
      const float densityScale=scalar(fog,"densityScale",1,0,100);
      if(volumes.size()>mist.volumes.size())throw std::runtime_error("summitMist supports eight volumes");
      mist.medium={float(volumes.size()),scalar(fog,"phaseG",.72f,-.95f,.95f),
                   scalar(fog,"sunShare",1,0,10),scalar(fog,"farWorld",1800,1,100000)};
      mist.unshadowedControl=fog.flag("unshadowedControl");
      for(size_t i=0;i<volumes.size();i++){
        const auto& src=volumes[i];auto& v=mist.volumes[i];
        float density=scalar(src,"density",1,0,100);
        v.centerSigma=vector(src,"position",{0,0,0,densityScale*.0006f*density/(1+.5f*density)});
        v.radiiShape=vector(src,"halfSize",{1,1,1,0});
        const auto shape=src.str("shape","ellipsoid");
        if(shape=="box")v.radiiShape.w=1;
        else if(shape=="sphere")v.radiiShape.y=v.radiiShape.z=v.radiiShape.x;
        else if(shape!="ellipsoid")throw std::runtime_error("unknown summitMist shape");
        if(std::min({v.radiiShape.x,v.radiiShape.y,v.radiiShape.z})<=0)
          throw std::runtime_error("non-positive summitMist halfSize");
        v.rotationFeather=vector(src,"rotationDegrees",{0,0,0,scalar(src,"edgeFeather",.5f,0,1)});
      }
    }
    if(c.flag("enabled") && c.flag("realScaleSea")){
      auto& sea=l.sea.emplace();
      sea.shape={scalar(c,"billowSizeM",115,8,4000),scalar(c,"billowReliefM",46,1,1000),
                    scalar(c,"seaExtinctionPerM",.22f,.001f,5),scalar(c,"upperBankDepthM",180,5,2000)};
      sea.boundary={1000*scalar(c,"upperBankRadiusKm",24,.25f,500),
                    scalar(c,"seaFringeHeightM",12,1,100),scalar(c,"seaFringeExtinctionPerKm",.075f,0,2),0};
      // A real-scale range near farZ still has valid raster depth.
      u.aerial.w=1;
    }
    const auto cloudDiagnostic=c.str("spectralDiagnostic","full");
    if(cloudDiagnostic=="previous")l.cloudDiagnostic=1;
    else if(cloudDiagnostic=="diffuseOnly")l.cloudDiagnostic=2;
    else if(cloudDiagnostic=="previousDiffuseOnly")l.cloudDiagnostic=3;
    else if(cloudDiagnostic!="full")throw std::runtime_error("unknown cloud lighting diagnostic");
    const auto diagnostic=a.str("scatteringDiagnostic","full");
    if(diagnostic=="single")sp.profile.w=1;
    else if(diagnostic=="directionalFirstEvent")sp.profile.w=2;
    else if(diagnostic!="full")throw std::runtime_error("unknown scattering diagnostic");
    sp.sulfate={scalar(a,"stratosphericAngstrom",1.2f,0,3),scalar(a,"stratosphericAlbedo",1,.5f,1),
                scalar(a,"stratosphericG",.7f,-.9f,.95f),0};
    float sigma=sp.layer.x, centre=sp.aerosol.w;
    float mass=.5f*(std::erf((100-centre)/(1.41421356f*sigma))+std::erf(centre/(1.41421356f*sigma)));
    sp.sulfate.w=1.f/(2.50662827f*sigma*mass);
    u.sunTint={1,1,1,120000*sp.camera.x};
  }else if(model!="stock")throw std::runtime_error("unknown atmosphere model");
  l.clouds=c.flag("enabled"); l.fullRes=c.flag("fullRes");
  u.cloudLayer={scalar(c,"baseZ",140,-1e6,1e6),scalar(c,"topZ",520,-1e6,1e6),scalar(c,"coverage",0.6f,0,1),scalar(c,"density",1,0,20)};
  if (u.cloudLayer.y <= u.cloudLayer.x) throw std::runtime_error("topZ must exceed baseZ");
  u.cloudWind=vector(c,"windSpeedXY",{3,1,scalar(c,"noiseScale",0.0014f,1e-7f,1),scalar(c,"terrainSoftFadeDist",160,0.01f,1e5)},2);
  u.cloudTint=vector(c,"warmScatterTint",{1,0.25f,0.09f,scalar(c,"warmScatterDepthStrength",scalar(c,"warmScatterStrength",0.75f,0,4),0,4)});
  u.cloudShadow=vector(c,"deepShadowTint",{0.11f,0.14f,0.25f,scalar(c,"ambientSkyBounce",0.25f,0,10)});
  u.cloudPhase={scalar(c,"gForward",0.75f,0,.98f),scalar(c,"gBack",-0.25f,-.98f,0),scalar(c,"silverLiningIntensity",scalar(c,"silverLining",0.8f,0,8),0,8),l.clouds?1.f:0.f};
  u.cloudQuality={scalar(c,"primarySteps",l.fullRes?96:32,l.fullRes?64:8,128),scalar(c,"lightSteps",l.fullRes?7:4,l.fullRes?6:1,8),0,0};
  u.valley=vector(c,"valleyCenterXY",{0,0,scalar(c,"valleyRadius",0,0,1e6),scalar(c,"summitClearRadius",0,0,1e6)},2);
  u.cirrus={scalar(c,"cirrusAltitudeZ",1800,-1e5,1e5),scalar(c,"cirrusCoverage",0,0,1),scalar(c,"cirrusIntensity",0.25f,0,4),0};
  l.volumetricOverride=v.flag("overrideEnabled");
  // The existing Froxel executor maps skyThreshold [0.55,0.99] to g [0,0.22].
  l.volume={scalar(v,"intensity",1,0,20),scalar(v,"density",0.25f,0,10),scalar(v,"anisotropy",0.08f,0,.22f),0};
  l.volumeTint=vector(v,"tint",{1,1,1,0});
  l.bloom=scalar(g,"bloomIntensity",0,0,20);
  auto tone=g.str("tonemap","aces");
  if (tone!="none" && tone!="aces" && tone!="agx") throw std::runtime_error("unsupported tonemap");
  u.grade={scalar(g,"exposure",0,-16,16),scalar(g,"saturation",1,0,4),scalar(g,"contrast",1,0.01f,4),scalar(g,"vignette",0,0,1)};
  u.film={scalar(g,"letterboxAspect",0,0,10),tone=="agx"?2.f:tone=="aces"?1.f:0.f,0,0};
  u.lift=vector(g,"lift",{0,0,0,0}); u.gamma=vector(g,"gamma",{1,1,1,0}); u.gain=vector(g,"gain",{1,1,1,0});
  auto& k=l.camera; k.enabled=cam.flag("enabled"); k.legacyMirror=cam.flag("legacyMirror");
  k.eye=vector(cam,"eye",k.eye); k.target=vector(cam,"target",k.target); k.up=vector(cam,"up",k.up);
  k.fov=scalar(cam,"fovDeg",60,1,170); k.nearZ=scalar(cam,"nearZ",4,0.001f,1e5);
  k.farZ=scalar(cam,"farZ",25000,k.nearZ+0.001f,1e7); k.roll=scalar(cam,"rollDeg",0,-36000,36000);
  const auto& stars=j["stars"];
  const auto starModel=stars.str("model","procedural");
  if(starModel=="catalog"){
    if(!l.spectral)throw std::runtime_error("catalog stars require atmosphere.model=spectral");
    auto& q=l.catalog.emplace();
    q.atlas=fs::u8path(stars.str("atlas",""));
    if(q.atlas.empty())q.atlas=envPath(L"WARVK_STAR_ATLAS");
    if(q.atlas.empty())throw std::runtime_error("catalog stars require stars.atlas or WARVK_STAR_ATLAS");
    q.latitude=scalar(stars,"latitudeDeg",29.6,-90,90);
    q.sidereal=scalar(stars,"localSiderealTimeHours",17.6,-1e6,1e6);
    q.north=scalar(stars,"northAzimuthDeg",90,-36000,36000);
    q.epoch=scalar(stars,"epochYear",2000,1800,2200);
    q.pointSources=stars.flag("pointSources",true);
    q.figures=stars.flag("constellationFigures");
    q.intensity=u.night.z;u.night.z=0;
    q.halpha=scalar(stars,"hAlphaScale",1,0,100);
    q.airglow={scalar(stars,"greenRayleigh",200,0,10000),scalar(stars,"redRayleigh",45,0,10000),
               scalar(stars,"sodiumRayleigh",45,0,10000),scalar(stars,"continuumCdM2",.000035,0,1)};
    q.layerKm=scalar(stars,"airglowAltitudeKm",95,85,300);
    q.psf=scalar(stars,"psfSigmaPx",.32,.15,.65);
    q.saturation=scalar(stars,"saturation",1,0,4);
    q.contrast=scalar(stars,"contrast",1,.25f,4);
    q.photographic=stars.flag("photographicExposure");
    auto& n=q.nightLaw;
    n.x=scalar(stars,"nightEV100",n.x,-16,10);
    n.y=scalar(stars,"nightAdaptationFraction",n.y,0,1);
    n.z=scalar(stars,"nightReferenceLux",n.z,.000001f,1000);
    n.w=scalar(stars,"nightAdditionalLux",n.w,0,1000);
    q.nightJoinWidth=scalar(stars,"nightJoinWidthEV",q.nightJoinWidth,0,2);
    q.zodiacalPoleS10=scalar(stars,"zodiacalPoleS10",q.zodiacalPoleS10,0,1000);
    q.scatteredStarlightScale=scalar(stars,"scatteredStarlightScale",q.scatteredStarlightScale,0,10);
  }else if(starModel!="procedural")throw std::runtime_error("unknown stars.model");
  if(!direct)return l;
  const auto& lighting=j["lighting"];
  if(j.has("lighting"))lighting.as<Json::Object>();
  l.skySamples=int(scalar(lighting,"samples",96,1,8192));
  l.writeTerm=lighting.flag("writeTerm",true);
  l.skyScale=scalar(lighting,"skyScale",1,0,1000);
  l.skySpecularScale=scalar(lighting,"skySpecularScale",1,0,1000);
  l.bounceScale=scalar(lighting,"bounceScale",1,0,1000);
  float coverage=scalar(lighting,"coverageSamples",4,1,4);
  if(coverage!=1 && coverage!=4)throw std::runtime_error("coverageSamples must be 1 or 4");
  l.coverageSamples=int(coverage);
  l.coverageEdgesOnly=lighting.flag("coverageEdgesOnly",false);
  l.coverageCenterWeight=scalar(lighting,"coverageCenterWeight",0,0,1);
  l.keyTint=vector(lighting,"keyTint",{1,1,1,0});
  l.fillTint=vector(lighting,"fillTint",{1,1,1,0});
  l.ambientFloor=scalar(lighting,"ambientFloor",0,0,100);
  l.reconstruction=scalar(lighting,"reconstruction",1,0,1);
  l.shoulder=scalar(lighting,"shoulder",1,0,1);
  l.silhouette=scalar(lighting,"silhouette",0,0,1);
  constexpr std::array terms={"all","sun","fires","skyDiffuse","skySpecular","bounce","emission","sky","d2Fill","shadowCost","nearestCost","d2Specular"};
  auto term=lighting.str("term","all");
  auto it=std::find(terms.begin(),terms.end(),term);
  if(it==terms.end())throw std::runtime_error("unknown lighting term "+term);
  l.term=int(it-terms.begin());
  constexpr const char* keys[]={"fire0","fire1","fire2","fire3"};
  for(size_t i=0;i<std::size(keys);++i){
    if(!j.has(keys[i]))continue;
    if(!l.fires)l.fires.emplace();
    const auto& light=j[keys[i]];light.as<Json::Object>();
    auto& dst=(*l.fires)[i];
    dst.positionRadius=vector(light,"position",{0,0,0,scalar(light,"radius",2,.001f,1e5f)});
    dst.colorIntensity=vector(light,"color",{1,.32f,.075f,scalar(light,"intensity",0,0,1e7f)});
    for(unsigned k=0;k<3;++k)if(dst.colorIntensity[k]<0)throw std::runtime_error("negative fire colour");
    dst.range=scalar(light,"range",100,.001f,1e6f);
    dst.flicker=scalar(light,"flicker",0,0,1);
    dst.frequency=scalar(light,"frequencyHz",4,0,100);
    dst.phase=scalar(light,"phase",float(i),-1e5f,1e5f);
  }
  return l;
}
fs::path discoverConfig(uint32_t gamePid) {
  auto env=envPath(L"WARVK_CINEMATIC_CONFIG");
  if (!env.empty()) {
    if (!env.is_absolute()) throw std::runtime_error("WARVK_CINEMATIC_CONFIG must be absolute");
    return env;
  }
  wchar_t name[32768]; DWORD count=32768;
  HANDLE game=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,gamePid);
  bool ok=game && QueryFullProcessImageNameW(game,0,name,&count);
  if (game) CloseHandle(game);
  auto p=(ok ? fs::path(std::wstring(name,count)).parent_path() : fs::current_path()) / L"WarVK/cinematic_config.json";
  return fs::exists(p) || !envPath(L"WARVK_CINEMATIC_CAPTURE_DIR").empty() ? p : fs::path{};
}
Config loadConfig(const fs::path& p) {
  Config c; c.path=p;
  auto capDir=envPath(L"WARVK_CINEMATIC_CAPTURE_DIR");
  c.source=(!fs::exists(p) && !capDir.empty()) ? Json{Json::Object{}} : readJson(p);
  auto& j=c.source; j.as<Json::Object>(); c.enabled=j.flag("enabled",!capDir.empty());
  if (!c.enabled) return c;
  const auto directEnv=_wgetenv(L"WARVK_RT_DIRECT");
  c.rayDirect=directEnv?std::wstring_view(directEnv)==L"1":j.flag("rayTracedDirect");
  auto resolveAtlas=[&](Json& row) {
    if(row["stars"].has("atlas") && !row["stars"].str("atlas","").empty()){
      auto path=(p.parent_path()/fs::u8path(row["stars"].str("atlas",""))).u8string();
      auto& fields=std::get<Json::Object>(std::get<Json::Object>(row.value).at("stars").value);
      fields["atlas"]=Json{std::string(path.begin(),path.end())};
    }
  };
  resolveAtlas(j);
  c.look=decodeLook(j,c.rayDirect); c.hot=j.flag("shaderHotReload") || envPath(L"WARVK_SHADER_HOT_RELOAD")==L"1";
  c.hideUi=j.flag("hideUiOverlay"); c.scrub=j.number("scrubTime",-1);
  auto relative=[&](const std::string& s){return p.parent_path()/fs::u8path(s);};
  c.shaderDir=relative(j.str("shaderSourceDir",WARVK_SHADER_SOURCE_DIR));
  if (j.has("glslangValidator")) c.compiler=relative(j.str("glslangValidator"));
  auto sidecar=[&](const char* field,const char* file,fs::path& path,Json& dst,Json fallback){
    path=relative(j.str(field,file));
    dst=j.has(field) || fs::exists(path) ? readJson(path) : std::move(fallback);
  };
  sidecar("scene","cinematic_scene.json",c.scenePath,c.scene,Json{Json::Object{}});
  sidecar("timeline","cinematic_timeline.json",c.timelinePath,c.timeline,Json{Json::Array{}});
  c.scene.as<Json::Object>(); c.timeline.as<Json::Array>();
  for(auto& row:std::get<Json::Array>(c.timeline.value))resolveAtlas(row);
  if(c.rayDirect && !c.scene.list("instances").empty())
    c.sceneReference=vector(c.scene.list("instances").front(),"pos",{});
  const auto& cap=j["capture"];
  c.capture.enabled=cap.flag("enabled") || !capDir.empty();
  c.capture.verifyFinite=cap.flag("verifyFinite");
  c.capture.actorClock=cap.flag("actorClock");
  c.actorOnly=j.flag("nativeActorOnly");
  if(c.actorOnly && (!c.capture.actorClock || !c.hideUi))
    throw std::runtime_error("nativeActorOnly requires actorClock and hideUiOverlay");
  if(c.capture.actorClock){
    if(!c.capture.enabled)throw std::runtime_error("actor clock requires capture");
    c.capture.actorWriteMs=uint32_t(scalar(cap,"actorWriteTimeoutMs",5000,1,60000));
    c.capture.actorWaitMs=uint32_t(scalar(cap,"actorWaitTimeoutMs",45000,100,120000));
  }
  c.capture.output=capDir.empty()?relative(cap.str("outputDir","capture")):capDir;
  c.capture.fps=scalar(cap,"fps",60,1,1000); c.capture.start=cap.number("startTime",0);
  c.capture.end=cap.number("endTime",0);
  if (c.capture.end && c.capture.end<c.capture.start) throw std::runtime_error("invalid capture interval");
  if (!cap.flag("beforeUi",true)) throw std::runtime_error("capture requires beforeUi");
  c.capture.maxFrames=uint32_t(scalar(cap,"maxFrames",0,0,1e7));
  c.capture.warmup=uint32_t(scalar(cap,"warmupFrames",4,0,600));
  return c;
}
ConfigWatch::ConfigWatch(Config c): current(std::move(c)) { watch(); }
void ConfigWatch::watch() {
  stamps.clear();
  for (auto& p:{current.path,current.scenePath,current.timelinePath}) if (!p.empty()) stamps.emplace(p,stamp(p));
  if(!current.scenePath.empty())acceptedSceneStamp=stamps.at(current.scenePath);
}
bool ConfigWatch::sceneChanged(const Config& c)const{
  return c.scenePath!=current.scenePath || stamp(c.scenePath)!=acceptedSceneStamp;
}
bool ConfigWatch::poll(const std::function<void(const Config&)>& validate) {
  auto now=Clock::now(); if (now<next) return false;
  next=now+std::chrono::milliseconds(250);
  bool changed=false;
  for (auto& [path,t]:stamps) {auto v=stamp(path); changed |= v!=t; t=v;}
  if (!changed && failedRevision.empty()) return false;
  try {
    auto candidate=loadConfig(current.path);
    candidate.rayDirect=current.rayDirect; // The device switch belongs to this process.
    validate(candidate); current=std::move(candidate); watch();
    failedRevision.clear(); ++revision;
    std::fprintf(stderr,"Cinema accepted config revision %llu\n",(unsigned long long)revision);
    return true;
  } catch (const std::exception& e) {
    if (failedRevision!=e.what()) std::fprintf(stderr,"Cinema reload: %s\n",e.what());
    failedRevision=e.what();
    return false;
  }
}
}
