#include "film_timers.h"
#include <iomanip>
#include <stdexcept>

namespace warvk::rt {
using namespace dxvk;
static constexpr const char* names[] = {"frame","camera_color","mask_depth","cascade_map",
  "cascade_receiver","sky","clouds","grade","readback_copy","readback_wait","png_encode_write",
  "png_publish_manifest","scene_upload","set_inclusive","png_encode","png_file_stream","direct_scene","direct_rays","direct_restore","direct_protected_post","disc_probe","sky_capture","spectral_columns","spectral_multiple","spectral_solar","spectral_view","spectral_aerial","spectral_resolve","spectral_ambient","summit_mist","catalog_dome"};
static_assert(std::size(names)==size_t(Pass::Count));

FilmTimers::Page::Page(const Rc<DxvkDevice>& d) : vk(d->vkd()) {
  VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
  info.queryType=VK_QUERY_TYPE_TIMESTAMP;
  info.queryCount=2*Capacity;
  if (vk->vkCreateQueryPool(vk->device(),&info,nullptr,&pool)!=VK_SUCCESS) pool=VK_NULL_HANDLE;
}
FilmTimers::Page::~Page() {
  if (pool) vk->vkDestroyQueryPool(vk->device(),pool,nullptr);
}
FilmTimers::FilmTimers(const Rc<DxvkDevice>& d) : device(d) {
  auto fn = d->vki()->vkGetPhysicalDeviceQueueFamilyProperties;
  uint32_t count = 0;
  fn(d->adapter()->handle(),&count,nullptr);
  std::vector<VkQueueFamilyProperties> props(count);
  fn(d->adapter()->handle(),&count,props.data());
  const unsigned bits = props.at(d->queues().graphics.queueFamily).timestampValidBits;
  if (bits && bits <= 64) mask = UINT64_MAX >> (64-bits);
  periodMs = d->properties().core.properties.limits.timestampPeriod / 1e6;
}

void FilmTimers::begin() {
  page=nullptr;
  if (mask) for (auto& slot:pages) {
    if (!slot) slot=new Page(device);
    if (slot->pool && slot->retired()) {
      page=slot.ptr();
      page->vk->vkResetQueryPool(device->handle(),page->pool,0,2*Capacity);
      break;
    }
  }
  sunReference[3]=-1;
  metrics = {};
  used = 0;
  instances = triangles = maskTriangles = acceptedCasters = 0;
  gpuStarted = false;
  drawList = nullptr; declined = poseHash = cameraHash = 0;
  wall = Clock::now();
}
void FilmTimers::beginGpu() {
  if (!gpuStarted) { gpuStarted = true; start(Pass::Frame); }
}
static bool onGpu(Pass p) { return p != Pass::Wait && p != Pass::Png && p != Pass::Publish && p != Pass::Encode && p != Pass::File; }

void FilmTimers::stamp(uint32_t index) {
  // Each list that refers to this pool retains it until GPU retirement.
  drawList->track(Rc<Page>(page));
  drawList->cmdWriteTimestamp(DxvkCmdBuffer::ExecBuffer,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,page->pool,index);
}

void FilmTimers::start(Pass p) {
  auto& m = metrics[size_t(p)];
  m.pair = SIZE_MAX;
  if (onGpu(p)) {
    if (!page || used>=Capacity) m.missing=true;
    else {
      m.pair=used++;
      passes[m.pair]=p;
      stamp(uint32_t(2*m.pair));
    }
  }
  if (p==Pass::Raster || p==Pass::Mask) beforeDraw=drawList->statCounters().getCtr(DxvkStatCounter::CmdDrawCalls);
  m.since = Clock::now();
}
void FilmTimers::stop(Pass p) {
  auto& m = metrics[size_t(p)];
  m.cpuMs += std::chrono::duration<double,std::milli>(Clock::now()-m.since).count();
  ++m.calls;
  if (m.pair != SIZE_MAX) stamp(uint32_t(2*m.pair+1));
}
void FilmTimers::draw(uint32_t count,uint32_t indices,bool maskDraw) {
  if (drawList->statCounters().getCtr(DxvkStatCounter::CmdDrawCalls)==beforeDraw) { ++declined; return; }
  const uint64_t tris = uint64_t(count)*(indices/3);
  if (maskDraw) maskTriangles += tris;
  else { instances += count; triangles += tris; }
}

// Diagnostic fingerprints of ordered instance bytes and the primary projection.
static uint64_t hashWords(uint64_t hash,const void* data,size_t bytes) {
  auto p=static_cast<const uint8_t*>(data);
  for (size_t i=0;i<bytes;i+=8) {
    uint64_t word;
    std::memcpy(&word,p+i,8);
    hash=(hash^word)*1099511628211ull;
  }
  return hash;
}
void FilmTimers::pose(size_t batch,const void* instances,size_t bytes) {
  poseHash=hashWords(poseHash^batch,instances,bytes);
}
void FilmTimers::camera(const void* matrix) { cameraHash=hashWords(0,matrix,64); }

void FilmTimers::splitPng(double ms,double streamMs) {
  metrics[size_t(Pass::File)].cpuMs = streamMs;
  metrics[size_t(Pass::Encode)].cpuMs = ms-streamMs;
  metrics[size_t(Pass::File)].calls = metrics[size_t(Pass::Encode)].calls = 1;
  auto& publish = metrics[size_t(Pass::Publish)];
  publish.cpuMs -= ms;
  metrics[size_t(Pass::Png)].cpuMs = ms;
  metrics[size_t(Pass::Png)].calls = 1;
}

void FilmTimers::finish(const std::filesystem::path& directory,uint64_t serial,double filmTime) {
  // The ordinary capture has already waited for its colour bytes. A late or
  // unsupported timestamp stays null. No diagnostic wait or extra submission.
  const auto complete=Clock::now();
  metrics[size_t(Pass::Frame)].cpuMs = std::chrono::duration<double,std::milli>(complete-wall).count();
  if (used) {
    const auto status=page->vk->vkGetQueryPoolResults(device->handle(),page->pool,0,uint32_t(2*used),
        2*used*sizeof(results[0]),results.data(),sizeof(results[0]),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    for (size_t i=0;i<used;++i) {
      auto& m=metrics[size_t(passes[i])];
      const auto& a=results[2*i];
      const auto& b=results[2*i+1];
      if ((status==VK_SUCCESS || status==VK_NOT_READY) && a[1] && b[1])
        m.gpuMs+=double((b[0]-a[0])&mask)*periodMs;
      else m.missing=true;
    }
  }
  if (directory != destination || !out.is_open()) {
    out.close();
    const auto path = directory/"rt_film_timing.jsonl";
    if (std::filesystem::exists(path)) throw std::runtime_error("film timing output already exists");
    out.open(path);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    destination = directory;
    lastView = {};
  }
  const auto heaps = device->adapter()->getMemoryHeapInfo();
  uint64_t committed=0, budget=0, logical=0, reserved=0;
  for (uint32_t i=0;i<heaps.heapCount;++i) {
    if (!(heaps.heaps[i].heapFlags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)) continue;
    committed+=heaps.heaps[i].memoryCommitted;
    budget+=heaps.heaps[i].memoryBudget;
    const auto alloc=device->getMemoryStats(i);
    logical+=alloc.memoryUsed; reserved+=alloc.memoryAllocated;
  }
  out << std::setprecision(15) << "{\"version\":1,\"frame\":" << serial << ",\"t\":" << filmTime
      << ",\"local_logical_bytes\":" << logical << ",\"local_reserved_bytes\":" << reserved
      << ",\"local_committed_bytes\":" << committed << ",\"local_budget_bytes\":" << budget
      << ",\"pose_hash\":\"" << std::hex << poseHash << "\",\"camera_hash\":\"" << cameraHash << "\"" << std::dec
      << ",\"declined_draws\":" << declined << ",\"load_ms\":" << coldLoadMs << ",\"placed\":" << instances << ",\"triangles\":" << triangles
      << ",\"mask_triangles\":" << maskTriangles << ",\"legacy_accepted\":" << acceptedCasters << ",\"passes\":{";
  for (size_t i=0; i<metrics.size(); ++i) {
    auto& m = metrics[i];
    if(i>=size_t(Pass::DirectScene) && !m.calls)continue;
    if (i) out << ',';
    out << '"' << names[i] << "\":{\"calls\":" << m.calls << ",\"cpu_ms\":" << m.cpuMs << ",\"gpu_ms\":";
    if (m.missing || !onGpu(Pass(i))) out << "null";
    else out << m.gpuMs;
    out << '}';
  }
  out << '}';
  if(sunReference[3]>=0) out << ",\"sun_disc_visible_fraction\":" << sunReference[3]
      << ",\"sun_reference_radiance_rgb\":[" << sunReference[0] << ',' << sunReference[1] << ',' << sunReference[2] << ']';
  out << ",\"view_interval_ms\":";
  if (lastView==Clock::time_point{}) out << "null";
  else out << std::chrono::duration<double,std::milli>(complete-lastView).count();
  lastView=complete;
  out << "}\n" << std::flush;
}
}
