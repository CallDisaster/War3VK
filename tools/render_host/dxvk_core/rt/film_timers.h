#pragma once
#include "../../../../src/dxvk/dxvk_device.h"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>

namespace warvk::rt {
enum class Pass { Frame, Raster, Mask, Map, Receiver, Sky, Clouds, Grade, Copy,
                  Wait, Png, Publish, Upload, SetTotal, Encode, File, DirectScene, DirectRays, DirectRestore, DirectProtectedPost, DiscProbe, SkyCapture, SpectralColumns, SpectralMultiple, SpectralSolar, SpectralView, SpectralAerial, SpectralResolve, SpectralAmbient, SummitMist, CatalogDome, Count };

// Owned by one NextGenRuntime. Only captured frames issue queries. DXVK tracks
// its physical query handles on the recording lists across intervening submits.
class FilmTimers {
  using Clock = std::chrono::steady_clock;
  static constexpr unsigned Capacity = 2048;
  class Page : public dxvk::RcObject {
  public:
    explicit Page(const dxvk::Rc<dxvk::DxvkDevice>& device);
    ~Page();
    bool retired() { incRef(); return decRef()==1; }
    dxvk::Rc<dxvk::vk::DeviceFn> vk;
    VkQueryPool pool=VK_NULL_HANDLE;
  };
  struct Metric { Clock::time_point since; size_t pair; double cpuMs, gpuMs; uint32_t calls; bool missing; };
  dxvk::Rc<dxvk::DxvkDevice> device;
  std::array<dxvk::Rc<Page>,2> pages;
  Page* page = nullptr;
  std::array<Pass,Capacity> passes;
  std::array<std::array<uint64_t,2>,2*Capacity> results;
  void stamp(uint32_t index);
  std::array<Metric,size_t(Pass::Count)> metrics{};
  size_t used = 0;
  uint64_t mask = 0;
  double periodMs = 0;
  Clock::time_point wall, lastView;
  bool gpuStarted = false;
  uint64_t beforeDraw=0, declined=0, poseHash=0, cameraHash=0;
  std::ofstream out;
  std::filesystem::path destination;
  uint64_t instances = 0, triangles = 0, maskTriangles = 0, acceptedCasters = 0;
public:
  explicit FilmTimers(const dxvk::Rc<dxvk::DxvkDevice>& device);
  dxvk::DxvkCommandList* drawList = nullptr; // borrowed only across the current glTF draw loop
  double coldLoadMs = 0;
  std::array<float,4> sunReference{0,0,0,-1};
  void pose(size_t batch,const void* instances,size_t bytes);
  void camera(const void* matrix);
  void begin();
  void beginGpu();
  void start(Pass pass);
  void stop(Pass pass);
  void draw(uint32_t count,uint32_t indices,bool maskDraw);
  void splitPng(double totalMs,double streamMs);
  void casters(uint64_t accepted) { acceptedCasters += accepted; }
  void finish(const std::filesystem::path& directory,uint64_t serial,double filmTime);
};
}
