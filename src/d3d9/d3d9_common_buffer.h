#pragma once

#include "../dxvk/dxvk_device.h"
#include "../dxvk/dxvk_cs.h"

#include "d3d9_device_child.h"
#include "d3d9_format.h"
#include "war3/tools/war3_resource_residency_census.h"
#if defined(WARVK_D3D9_MIGRATION_CENSUS_DEV)
#include "d3d9_buffer_census.h"
#endif

#include <atomic>
#include <utility>

namespace dxvk {

  /**
   * \brief Buffer map mode
   */
  enum D3D9_COMMON_BUFFER_MAP_MODE {
    D3D9_COMMON_BUFFER_MAP_MODE_BUFFER,
    D3D9_COMMON_BUFFER_MAP_MODE_DIRECT
  };

  /**
   * \brief Common buffer descriptor
   */
  struct D3D9_BUFFER_DESC {
    D3DRESOURCETYPE Type;
    UINT            Size;
    DWORD           Usage;
    D3D9Format      Format;
    D3DPOOL         Pool;
    DWORD           FVF;
  };

  /**
   * \brief The type of buffer you want to use
   */
  enum D3D9_COMMON_BUFFER_TYPE {
    D3D9_COMMON_BUFFER_TYPE_MAPPING,
    D3D9_COMMON_BUFFER_TYPE_STAGING,
    D3D9_COMMON_BUFFER_TYPE_REAL
  };

  struct D3D9Range {
    D3D9Range() { Clear(); }

    D3D9Range(uint32_t min, uint32_t max)
    : min(min),
      max(max) {

    }

    inline bool IsDegenerate() const { return min == max; }

    inline void Conjoin(D3D9Range range) {
      if (IsDegenerate())
        *this = range;
      else {
        min = std::min(range.min, min);
        max = std::max(range.max, max);
      }
    }

    inline bool Overlaps(D3D9Range range) {
      if (IsDegenerate())
        return false;

      return range.max > min && range.min < max;
    }

    inline void Clear() { min = 0; max = 0; }

    uint32_t min = 0;
    uint32_t max = 0;
  };

  class D3D9CommonBuffer {
    static constexpr VkDeviceSize BufferSliceAlignment = 64;
  public:

    struct War3ActiveLock {
      uintptr_t ownerIdentity = 0;
      uint32_t offset = 0;
      uint32_t size = 0;
      uint32_t flags = 0;

      explicit operator bool() const {
        return ownerIdentity != 0;
      }
    };

    D3D9CommonBuffer(
            D3D9DeviceEx*      pDevice,
      const D3D9_BUFFER_DESC*  pDesc);

    ~D3D9CommonBuffer();

    HRESULT Lock(
            UINT   OffsetToLock,
            UINT   SizeToLock,
            void** ppbData,
            DWORD  Flags,
       uintptr_t   OwnerIdentity);

    HRESULT Unlock(uintptr_t OwnerIdentity);

    /**
    * \brief Determine the mapping mode of the buffer, (ie. direct mapping or backed)
    */
    D3D9_COMMON_BUFFER_MAP_MODE DetermineMapMode(const D3D9Options* options) const;

    /**
    * \brief Get the mapping mode of the buffer, (ie. direct mapping or backed)
    */
    inline D3D9_COMMON_BUFFER_MAP_MODE GetMapMode() const {
      return m_mapMode;
    }

    /**
    * \brief Abstraction for getting a type of buffer (mapping/staging/the real buffer) across mapping modes.
    */
    template <D3D9_COMMON_BUFFER_TYPE Type>
    inline const Rc<DxvkBuffer>& GetBuffer() const {
      if constexpr (Type == D3D9_COMMON_BUFFER_TYPE_MAPPING)
        return GetMapBuffer();
      else if constexpr (Type == D3D9_COMMON_BUFFER_TYPE_STAGING)
        return GetStagingBuffer();
      else //if constexpr (Type == D3D9_COMMON_BUFFER_TYPE_REAL)
        return GetRealBuffer();
    }

    template <D3D9_COMMON_BUFFER_TYPE Type>
    inline DxvkBufferSlice GetBufferSlice() const {
      return GetBufferSlice<Type>(0, m_desc.Size);
    }

    template <D3D9_COMMON_BUFFER_TYPE Type>
    inline DxvkBufferSlice GetBufferSlice(VkDeviceSize offset) const {
      return GetBufferSlice<Type>(offset, m_desc.Size - offset);
    }

    template <D3D9_COMMON_BUFFER_TYPE Type>
    inline DxvkBufferSlice GetBufferSlice(VkDeviceSize offset, VkDeviceSize length) const {
     if (likely(length && offset < m_desc.Size)) {
        return DxvkBufferSlice(GetBuffer<Type>(), offset,
          std::min<VkDeviceSize>(m_desc.Size - offset, length));
     }

      return DxvkBufferSlice();
    }

    inline Rc<DxvkResourceAllocation> DiscardMapSlice() {
      m_allocation = GetMapBuffer()->allocateStorage();
      // 这是应用线程的分配意图。在 BUFFER 映射模式下，它只表示 staging 分配，
      // 不是实际绘制后备；该信息严格仅供诊断，绝不参与 poison 匹配或清除。
      const uint64_t generation =
          m_war3MapAllocationGeneration.fetch_add(
              1u, std::memory_order_relaxed) + 1u;
      if (generation == 0u) {
        m_war3MapAllocationGeneration.store(
            1u, std::memory_order_relaxed);
      }
      return m_allocation;
    }

    inline Rc<DxvkResourceAllocation> GetMappedSlice() const {
      return m_allocation;
    }

    inline DWORD GetMapFlags() const      { return m_mapFlags; }
    inline void SetMapFlags(DWORD Flags)  { m_mapFlags = Flags; }

    inline const D3D9_BUFFER_DESC* Desc() const { return &m_desc; }
    inline uint64_t War3IdentityGeneration() const {
      return m_war3IdentityGeneration;
    }
    inline uint64_t War3MapAllocationGeneration() const {
      return m_war3MapAllocationGeneration.load(std::memory_order_relaxed);
    }
    inline uint64_t War3ContentGeneration() const {
      return m_war3ContentGeneration;
    }
    inline void War3MarkContentMutation() {
      if (++m_war3ContentGeneration == 0u)
        m_war3ContentGeneration = 1u;
    }
    // What the GPU reads for the draws of this moment, for a caster that is
    // drawn again later in the frame: the mapping itself, when the game only
    // ever appends to it (NOOVERWRITE) or takes a new one (DISCARD). Null for
    // a buffer that was once written over; that one has to be copied. See
    // docs/SHADOW_RANGE_AND_BUDGET.md; WARVK_SHADOW_KEEP_RING=0 copies all.
    Rc<DxvkResourceAllocation> War3AppendOnlyMapping() const;
    // Every lock for writing says what it touches. True for the first one
    // that writes over a part the mapping already gave out.
    inline bool War3NoteWrite(bool freshMapping, bool noOverwrite,
                              uint32_t begin, uint32_t end) {
      const bool appends = freshMapping || (noOverwrite && begin >= m_war3AppendedTo);
      m_war3AppendedTo = freshMapping ? end : std::max(m_war3AppendedTo, end);
      return !appends && !std::exchange(m_war3WrittenInPlace, true);
    }
    inline void War3MarkGpuSkinNativeTracked() noexcept {
      m_war3GpuSkinNativeTracked.store(true, std::memory_order_release);
    }
    inline bool War3GpuSkinNativeTracked() const noexcept {
      return m_war3GpuSkinNativeTracked.load(std::memory_order_acquire);
    }
    inline bool War3GetActiveLock(War3ActiveLock& lock) const {
      if (m_lockCount != 1u || !m_war3ActiveLock)
        return false;
      lock = m_war3ActiveLock;
      return true;
    }
    inline void War3RecordActiveLock(uintptr_t ownerIdentity,
                                     uint32_t offset,
                                     uint32_t size,
                                     uint32_t flags) {
      m_war3ActiveLock = m_lockCount == 0u
          ? War3ActiveLock{ownerIdentity, offset, size, flags}
          : War3ActiveLock{};
    }
    inline void War3ClearActiveLock() {
      m_war3ActiveLock = {};
    }
    inline void War3NoteResourceCensusLock(
        const war3::resource_census::ResourceLockEvent& event) const {
      war3::resource_census::NoteLock(m_war3ResourceCensus, event);
    }
    inline bool War3ResourceCensusEnabled() const {
      return m_war3ResourceCensus != nullptr;
    }
    inline void War3NoteResourceCensusUnlock() const {
      war3::resource_census::NoteUnlock(m_war3ResourceCensus);
    }
    inline void War3NoteResourceCensusUpload() const {
      war3::resource_census::NoteDeviceUpload(m_war3ResourceCensus, 0u);
    }

#if defined(WARVK_D3D9_MIGRATION_CENSUS_DEV)
    // Caller-attributed buffer census, from the public Lock/Unlock entries.
    // The cursor is read and written only inside the device's census cell.
    void CensusLock(UINT OffsetToLock, UINT SizeToLock, DWORD Flags, const void* Caller);
    void CensusUnlock();
    d3d9::migration::BufferCursor m_bufferCensusCursor;
#endif

    static HRESULT ValidateBufferProperties(const D3D9_BUFFER_DESC* pDesc, const bool IsExtended);

    /**
     * \brief The range of the buffer that was changed using Lock calls
     */
    inline D3D9Range& DirtyRange()  { return m_dirtyRange; }

    /**
    * \brief Whether or not the buffer was written to by the GPU (in IDirect3DDevice9::ProcessVertices)
    */
    inline bool NeedsReadback() const     { return m_needsReadback; }

    /**
    * \brief Sets whether or not the buffer was written to by the GPU
    */
    inline void SetNeedsReadback(bool state) { m_needsReadback = state; }

    inline uint32_t IncrementLockCount() { return ++m_lockCount; }
    inline uint32_t DecrementLockCount() {
      if (m_lockCount == 0)
        return 0;

      return --m_lockCount;
    }
    inline uint32_t GetLockCount() const { return m_lockCount; }

    /**
     * \brief Whether or not the staging buffer needs to be copied to the actual buffer
     */
    inline bool NeedsUpload() const { return m_desc.Pool != D3DPOOL_DEFAULT && !m_dirtyRange.IsDegenerate(); }

    void PreLoad();

    bool HasSequenceNumber() const {
      return m_mapMode != D3D9_COMMON_BUFFER_MAP_MODE_DIRECT;
    }

     /**
     * \brief Tracks sequence number
     *
     * Stores which CS chunk the resource was last used on.
     * \param [in] Seq Sequence number
     */
    void TrackMappingBufferSequenceNumber(uint64_t Seq) {
      m_seq = Seq;
    }


    /**
     * \brief Queries sequence number
     *
     * Returns which CS chunk the resource was last used on.
     * \returns Sequence number
     */
    uint64_t GetMappingBufferSequenceNumber() const {
      return HasSequenceNumber() ? m_seq
        : DxvkCsThread::SynchronizeAll;
    }

    bool DoPerDrawUpload() const {
      return m_desc.Pool == D3DPOOL_SYSTEMMEM && (m_desc.Usage & D3DUSAGE_DYNAMIC) != 0;
    }

  private:

    Rc<DxvkBuffer> CreateBuffer() const;
    Rc<DxvkBuffer> CreateStagingBuffer() const;

    inline const Rc<DxvkBuffer>& GetMapBuffer() const {
      return m_stagingBuffer != nullptr ? m_stagingBuffer : m_buffer;
    }

    inline const Rc<DxvkBuffer>& GetStagingBuffer() const {
      return m_stagingBuffer;
    }

    inline const Rc<DxvkBuffer>& GetRealBuffer() const {
      return m_buffer;
    }

    D3D9DeviceEx*               m_parent;
    const D3D9_BUFFER_DESC      m_desc;
    DWORD                       m_mapFlags = 0;
    bool                        m_needsReadback = false;
    D3D9_COMMON_BUFFER_MAP_MODE m_mapMode;

    Rc<DxvkBuffer>              m_buffer;
    Rc<DxvkBuffer>              m_stagingBuffer;

    Rc<DxvkResourceAllocation>  m_allocation;

    D3D9Range                   m_dirtyRange;

    uint32_t                    m_lockCount = 0;

    uint64_t                    m_seq = 0ull;
    uint64_t                    m_war3IdentityGeneration = 0ull;
    uint64_t                    m_war3ContentGeneration = 1ull;
    uint32_t                    m_war3AppendedTo = 0u;
    bool                        m_war3WrittenInPlace = false;
    std::atomic<uint64_t>       m_war3MapAllocationGeneration{1ull};
    std::atomic<bool>           m_war3GpuSkinNativeTracked{false};
    War3ActiveLock              m_war3ActiveLock;
    war3::resource_census::ResourceHandle m_war3ResourceCensus;

  };

}
