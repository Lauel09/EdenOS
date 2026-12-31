/*
 * vn_renderer_eden.c - EdenOS IOVirtIOGPUAccelUserClient renderer backend for
 * Mesa VirtIO-GPU Venus Vulkan 1.3 ICD.
 *
 * Talks directly to IOVirtIOGPUAccelUserClient (selectors 5..19 defined in
 * Kernel/Extensions/IOVirtIOGPU/VirtIOGPUProtocol.h) over IOKit with zero
 * Linux /dev/dri/renderD128 DRM ioctl emulation.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>

#include "util/os_misc.h"
#include "util/sparse_array.h"
#include "util/u_math.h"
#define VIRGL_RENDERER_UNSTABLE_APIS
#include "virtio-gpu/virglrenderer_hw.h"

#include "vn_renderer_internal.h"

/* VirtIO-GPU PCI IDs & protocol constants (VirtIO 1.1/1.2 §5.7) */
#define EDEN_VIRTGPU_PCI_VENDOR_ID         0x1af4u
#define EDEN_VIRTGPU_PCI_DEVICE_ID         0x1050u

#define EDEN_VIRTIO_GPU_F_VIRGL            (1u << 0)
#define EDEN_VIRTIO_GPU_F_RESOURCE_BLOB    (1u << 3)
#define EDEN_VIRTIO_GPU_F_CONTEXT_INIT     (1u << 4)

#define EDEN_VIRTIO_GPU_BLOB_MEM_GUEST        0x0001u
#define EDEN_VIRTIO_GPU_BLOB_MEM_HOST3D       0x0002u
#define EDEN_VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST 0x0003u

#define EDEN_VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE     0x0001u
#define EDEN_VIRTIO_GPU_BLOB_FLAG_USE_SHAREABLE    0x0002u
#define EDEN_VIRTIO_GPU_BLOB_FLAG_USE_CROSS_DEVICE 0x0004u

/* IOVirtIOGPUAccelUserClient selectors (VirtIOGPUProtocol.h ABI v2) */
enum {
   EDEN_SEL_ACCEL_INFO        = 5,
   EDEN_SEL_GET_CAPSET_INFO   = 6,
   EDEN_SEL_CTX_CREATE_3D     = 7,
   EDEN_SEL_CTX_DESTROY_3D    = 8,
   EDEN_SEL_SUBMIT_3D         = 9,
   EDEN_SEL_GET_FEATURES      = 10,
   EDEN_SEL_GET_CAPSET        = 11,
   EDEN_SEL_CREATE_BLOB       = 12,
   EDEN_SEL_DESTROY_RESOURCE  = 13,
   EDEN_SEL_MAP_BLOB          = 14,
   EDEN_SEL_UNMAP_BLOB        = 15,
   EDEN_SEL_ATTACH_RESOURCE   = 16,
   EDEN_SEL_DETACH_RESOURCE   = 17,
   EDEN_SEL_SUBMIT_3D_EX      = 18,
   EDEN_SEL_WAIT_FENCE        = 19,
};

#define EDEN_PAGE_ALIGN_SIZE 16384u

struct eden_renderer;

struct eden_shmem {
   struct vn_renderer_shmem base;
   mach_vm_address_t map_addr;
   mach_vm_size_t map_size;
   uint64_t shm_offset;
   bool shm_mapped;
   bool attached;
};

struct eden_bo {
   struct vn_renderer_bo base;
   uint32_t blob_mem;
   uint32_t blob_flags;
   mach_vm_address_t map_addr;
   mach_vm_size_t map_size;
   uint64_t shm_offset;
   bool shm_mapped;
   bool attached;
};

struct eden_sync {
   struct vn_renderer_sync base;
   mtx_t mutex;
   uint64_t value;
   uint64_t pending_fence;
   uint64_t pending_value;
};

struct eden_renderer {
   struct vn_renderer base;
   struct vn_instance *instance;

   io_connect_t conn;
   mtx_t io_mutex;

   uint64_t negotiated_features;
   uint64_t offered_features;
   uint64_t shm_size;
   uint64_t shm_cursor;
   uint32_t num_capsets;
   uint32_t ctx_id;
   uint32_t max_timeline_count;

   struct {
      enum virgl_renderer_capset id;
      uint32_t version;
      struct virgl_renderer_capset_venus data;
   } capset;

   uint32_t shmem_blob_mem;
   uint32_t bo_blob_mem;

   struct util_sparse_array shmem_array;
   struct util_sparse_array bo_array;
   struct vn_renderer_shmem_cache shmem_cache;
};

static inline uint64_t
eden_align_page(uint64_t sz)
{
   return (sz + EDEN_PAGE_ALIGN_SIZE - 1u) & ~(uint64_t)(EDEN_PAGE_ALIGN_SIZE - 1u);
}

static uint32_t
eden_timeout_ns_to_ms(uint64_t timeout_ns)
{
   if (timeout_ns == 0)
      return 1;
   if (timeout_ns >= 10000ULL * 1000000ULL)
      return 10000;
   uint64_t ms = (timeout_ns + 999999ULL) / 1000000ULL;
   return ms == 0 ? 1u : (uint32_t)ms;
}

static kern_return_t
eden_wait_fence(struct eden_renderer *eden, uint64_t fence_id,
                uint32_t timeout_ms, uint64_t *out_completed)
{
   uint64_t in[2] = { fence_id, (uint64_t)timeout_ms };
   uint64_t out[1] = { 0 };
   uint32_t out_cnt = 1;
   kern_return_t kr = IOConnectCallScalarMethod(
      eden->conn, EDEN_SEL_WAIT_FENCE, in, 2, out, &out_cnt);
   if (out_completed)
      *out_completed = out[0];
   return kr;
}

/* =========================================================================
 * Sync operations (timeline counters backed by VirtIO-GPU fence completion)
 * ========================================================================= */

static void
eden_sync_refresh_locked(struct eden_renderer *eden, struct eden_sync *sync)
{
   if (sync->pending_fence == 0)
      return;

   uint64_t completed = 0;
   if (eden_wait_fence(eden, 0, 1, &completed) == KERN_SUCCESS &&
       completed >= sync->pending_fence) {
      if (sync->pending_value > sync->value)
         sync->value = sync->pending_value;
      sync->pending_fence = 0;
   }
}

static VkResult
eden_sync_create(struct vn_renderer *renderer,
                 uint64_t initial_val,
                 uint32_t flags,
                 struct vn_renderer_sync **out_sync)
{
   (void)renderer;
   if (flags & VN_RENDERER_SYNC_SHAREABLE)
      return VK_ERROR_OUT_OF_DEVICE_MEMORY;

   struct eden_sync *sync = calloc(1, sizeof(*sync));
   if (!sync)
      return VK_ERROR_OUT_OF_HOST_MEMORY;

   mtx_init(&sync->mutex, mtx_plain);
   sync->value = initial_val;
   sync->pending_fence = 0;
   sync->pending_value = initial_val;
   sync->base.sync_id = 0;

   *out_sync = &sync->base;
   return VK_SUCCESS;
}

static void
eden_sync_destroy(struct vn_renderer *renderer,
                  struct vn_renderer_sync *_sync)
{
   (void)renderer;
   struct eden_sync *sync = (struct eden_sync *)_sync;
   mtx_destroy(&sync->mutex);
   free(sync);
}

static VkResult
eden_sync_reset(struct vn_renderer *renderer,
                struct vn_renderer_sync *_sync,
                uint64_t initial_val)
{
   (void)renderer;
   struct eden_sync *sync = (struct eden_sync *)_sync;
   mtx_lock(&sync->mutex);
   sync->value = initial_val;
   sync->pending_fence = 0;
   sync->pending_value = initial_val;
   mtx_unlock(&sync->mutex);
   return VK_SUCCESS;
}

static VkResult
eden_sync_read(struct vn_renderer *renderer,
               struct vn_renderer_sync *_sync,
               uint64_t *val)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;
   struct eden_sync *sync = (struct eden_sync *)_sync;
   mtx_lock(&sync->mutex);
   eden_sync_refresh_locked(eden, sync);
   *val = sync->value;
   mtx_unlock(&sync->mutex);
   return VK_SUCCESS;
}

static VkResult
eden_sync_write(struct vn_renderer *renderer,
                struct vn_renderer_sync *_sync,
                uint64_t val)
{
   (void)renderer;
   struct eden_sync *sync = (struct eden_sync *)_sync;
   mtx_lock(&sync->mutex);
   if (val > sync->value)
      sync->value = val;
   if (sync->pending_fence && val >= sync->pending_value)
      sync->pending_fence = 0;
   mtx_unlock(&sync->mutex);
   return VK_SUCCESS;
}

/* =========================================================================
 * Shmem operations (16 KiB-aligned VirtIO-GPU blobs mapped via IOKit)
 * ========================================================================= */

static void
eden_shmem_destroy_now(struct vn_renderer *renderer,
                       struct vn_renderer_shmem *_shmem)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;
   struct eden_shmem *shmem = (struct eden_shmem *)_shmem;

   if (shmem->map_addr) {
      IOConnectUnmapMemory64(eden->conn, shmem->base.res_id,
                             mach_task_self(), shmem->map_addr);
      shmem->map_addr = 0;
      shmem->base.mmap_ptr = NULL;
   }

   mtx_lock(&eden->io_mutex);
   if (shmem->shm_mapped) {
      uint64_t um_in[1] = { shmem->base.res_id };
      IOConnectCallScalarMethod(eden->conn, EDEN_SEL_UNMAP_BLOB,
                                um_in, 1, NULL, NULL);
      shmem->shm_mapped = false;
   }
   if (shmem->attached && eden->ctx_id) {
      uint64_t det_in[2] = { eden->ctx_id, shmem->base.res_id };
      IOConnectCallScalarMethod(eden->conn, EDEN_SEL_DETACH_RESOURCE,
                                det_in, 2, NULL, NULL);
      shmem->attached = false;
   }
   uint64_t des_in[1] = { shmem->base.res_id };
   IOConnectCallScalarMethod(eden->conn, EDEN_SEL_DESTROY_RESOURCE,
                             des_in, 1, NULL, NULL);
   mtx_unlock(&eden->io_mutex);
}

static void
eden_shmem_destroy(struct vn_renderer *renderer,
                   struct vn_renderer_shmem *shmem)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;
   if (vn_renderer_shmem_cache_add(&eden->shmem_cache, shmem))
      return;
   eden_shmem_destroy_now(&eden->base, shmem);
}

static struct vn_renderer_shmem *
eden_shmem_create(struct vn_renderer *renderer, size_t size)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;

   struct vn_renderer_shmem *cached =
      vn_renderer_shmem_cache_get(&eden->shmem_cache, size);
   if (cached) {
      cached->refcount = VN_REFCOUNT_INIT(1);
      return cached;
   }

   uint64_t aligned_sz = eden_align_page((uint64_t)size);
   uint64_t cb_in[4] = {
      eden->shmem_blob_mem,
      EDEN_VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE,
      0ULL,
      aligned_sz,
   };
   uint64_t cb_out[2] = { 0, 0 };
   uint32_t cb_cnt = 2;

   mtx_lock(&eden->io_mutex);
   kern_return_t kr = IOConnectCallScalarMethod(
      eden->conn, EDEN_SEL_CREATE_BLOB, cb_in, 4, cb_out, &cb_cnt);
   if (kr != KERN_SUCCESS || cb_out[0] == 0) {
      /* Fallback to GUEST blob if HOST3D_GUEST was rejected */
      cb_in[0] = EDEN_VIRTIO_GPU_BLOB_MEM_GUEST;
      cb_cnt = 2;
      kr = IOConnectCallScalarMethod(
         eden->conn, EDEN_SEL_CREATE_BLOB, cb_in, 4, cb_out, &cb_cnt);
   }
   if (kr != KERN_SUCCESS || cb_out[0] == 0) {
      mtx_unlock(&eden->io_mutex);
      return NULL;
   }

   uint32_t res_id = (uint32_t)cb_out[0];
   uint64_t actual_sz = cb_out[1] ? cb_out[1] : aligned_sz;

   uint64_t att_in[2] = { eden->ctx_id, res_id };
   kr = IOConnectCallScalarMethod(eden->conn, EDEN_SEL_ATTACH_RESOURCE,
                                  att_in, 2, NULL, NULL);
   bool attached = (kr == KERN_SUCCESS);

   uint64_t shm_offset = 0;
   bool shm_mapped = false;
   if (eden->shm_size > 0 && cb_in[0] != EDEN_VIRTIO_GPU_BLOB_MEM_GUEST) {
      uint64_t off = eden_align_page(eden->shm_cursor);
      if (off + actual_sz <= eden->shm_size) {
         uint64_t mb_in[2] = { res_id, off };
         uint64_t mb_out[2] = { 0, 0 };
         uint32_t mb_cnt = 2;
         kr = IOConnectCallScalarMethod(eden->conn, EDEN_SEL_MAP_BLOB,
                                        mb_in, 2, mb_out, &mb_cnt);
         if (kr == KERN_SUCCESS) {
            shm_offset = off;
            shm_mapped = true;
            eden->shm_cursor = off + eden_align_page(actual_sz);
         }
      }
   }
   mtx_unlock(&eden->io_mutex);

   mach_vm_address_t map_addr = 0;
   mach_vm_size_t map_size = 0;
   kr = IOConnectMapMemory64(eden->conn, res_id, mach_task_self(),
                             &map_addr, &map_size,
                             kIOMapAnywhere | kIOMapCopybackCache);
   if (kr != KERN_SUCCESS || !map_addr || map_size < size) {
      mtx_lock(&eden->io_mutex);
      if (shm_mapped) {
         uint64_t um_in[1] = { res_id };
         IOConnectCallScalarMethod(eden->conn, EDEN_SEL_UNMAP_BLOB,
                                   um_in, 1, NULL, NULL);
      }
      if (attached) {
         IOConnectCallScalarMethod(eden->conn, EDEN_SEL_DETACH_RESOURCE,
                                   att_in, 2, NULL, NULL);
      }
      uint64_t des_in[1] = { res_id };
      IOConnectCallScalarMethod(eden->conn, EDEN_SEL_DESTROY_RESOURCE,
                                des_in, 1, NULL, NULL);
      mtx_unlock(&eden->io_mutex);
      return NULL;
   }

   struct eden_shmem *shmem =
      util_sparse_array_get(&eden->shmem_array, res_id);
   *shmem = (struct eden_shmem){
      .base = {
         .refcount = VN_REFCOUNT_INIT(1),
         .res_id = res_id,
         .mmap_size = (size_t)actual_sz,
         .mmap_ptr = (void *)(uintptr_t)map_addr,
      },
      .map_addr = map_addr,
      .map_size = map_size,
      .shm_offset = shm_offset,
      .shm_mapped = shm_mapped,
      .attached = attached,
   };

   return &shmem->base;
}

/* =========================================================================
 * Buffer Object (BO) operations
 * ========================================================================= */

static void
eden_bo_invalidate(struct vn_renderer *renderer,
                   struct vn_renderer_bo *bo,
                   VkDeviceSize offset,
                   VkDeviceSize size)
{
   (void)renderer;
   (void)bo;
   (void)offset;
   (void)size;
}

static void
eden_bo_flush(struct vn_renderer *renderer,
              struct vn_renderer_bo *bo,
              VkDeviceSize offset,
              VkDeviceSize size)
{
   (void)renderer;
   (void)bo;
   (void)offset;
   (void)size;
}

static void *
eden_bo_map(struct vn_renderer *renderer, struct vn_renderer_bo *_bo)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;
   struct eden_bo *bo = (struct eden_bo *)_bo;

   if (bo->base.mmap_ptr)
      return bo->base.mmap_ptr;

   if (!(bo->blob_flags & EDEN_VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE))
      return NULL;

   /* For HOST3D / HOST3D_GUEST blobs when SHM BAR is available, issue MAP_BLOB first */
   if (eden->shm_size > 0 && !bo->shm_mapped &&
       bo->blob_mem != EDEN_VIRTIO_GPU_BLOB_MEM_GUEST) {
      mtx_lock(&eden->io_mutex);
      uint64_t off = eden_align_page(eden->shm_cursor);
      if (off + bo->base.mmap_size <= eden->shm_size) {
         uint64_t mb_in[2] = { bo->base.res_id, off };
         uint64_t mb_out[2] = { 0, 0 };
         uint32_t mb_cnt = 2;
         kern_return_t mb_kr = IOConnectCallScalarMethod(eden->conn, EDEN_SEL_MAP_BLOB,
                                                         mb_in, 2, mb_out, &mb_cnt);
         if (mb_kr == KERN_SUCCESS) {
            bo->shm_offset = off;
            bo->shm_mapped = true;
            eden->shm_cursor = off + eden_align_page(bo->base.mmap_size);
         }
      }
      mtx_unlock(&eden->io_mutex);
   }

   mach_vm_address_t map_addr = 0;
   mach_vm_size_t map_size = 0;
   kern_return_t kr = IOConnectMapMemory64(eden->conn, bo->base.res_id,
                                           mach_task_self(),
                                           &map_addr, &map_size,
                                           kIOMapAnywhere | kIOMapCopybackCache);
   if (kr == KERN_SUCCESS && map_addr && map_size >= bo->base.mmap_size) {
      bo->map_addr = map_addr;
      bo->map_size = map_size;
      bo->base.mmap_ptr = (void *)(uintptr_t)map_addr;
      return bo->base.mmap_ptr;
   }

   return bo->base.mmap_ptr;
}

static int
eden_bo_export_dma_buf(struct vn_renderer *renderer,
                       struct vn_renderer_bo *bo)
{
   /* EdenOS shares GPU blobs via IOSurface / virtio_res_id rather than Linux dma-buf fds */
   (void)renderer;
   (void)bo;
   return -1;
}

static bool
eden_bo_destroy(struct vn_renderer *renderer, struct vn_renderer_bo *_bo)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;
   struct eden_bo *bo = (struct eden_bo *)_bo;

   if (bo->map_addr) {
      IOConnectUnmapMemory64(eden->conn, bo->base.res_id,
                             mach_task_self(), bo->map_addr);
      bo->map_addr = 0;
      bo->base.mmap_ptr = NULL;
   }

   mtx_lock(&eden->io_mutex);
   if (bo->shm_mapped) {
      uint64_t um_in[1] = { bo->base.res_id };
      IOConnectCallScalarMethod(eden->conn, EDEN_SEL_UNMAP_BLOB,
                                um_in, 1, NULL, NULL);
      bo->shm_mapped = false;
   }
   if (bo->attached && eden->ctx_id) {
      uint64_t det_in[2] = { eden->ctx_id, bo->base.res_id };
      IOConnectCallScalarMethod(eden->conn, EDEN_SEL_DETACH_RESOURCE,
                                det_in, 2, NULL, NULL);
      bo->attached = false;
   }
   uint64_t des_in[1] = { bo->base.res_id };
   IOConnectCallScalarMethod(eden->conn, EDEN_SEL_DESTROY_RESOURCE,
                             des_in, 1, NULL, NULL);
   mtx_unlock(&eden->io_mutex);

   return true;
}

static uint32_t
eden_bo_blob_flags(VkMemoryPropertyFlags flags,
                   VkExternalMemoryHandleTypeFlags external_handles)
{
   uint32_t blob_flags = 0;
   if (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
      blob_flags |= EDEN_VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE;
   if (external_handles)
      blob_flags |= EDEN_VIRTIO_GPU_BLOB_FLAG_USE_SHAREABLE;
   if (external_handles & VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT)
      blob_flags |= EDEN_VIRTIO_GPU_BLOB_FLAG_USE_CROSS_DEVICE;
   return blob_flags;
}

static VkResult
eden_bo_create_from_device_memory(
   struct vn_renderer *renderer,
   VkDeviceSize size,
   vn_object_id mem_id,
   VkMemoryPropertyFlags flags,
   VkExternalMemoryHandleTypeFlags external_handles,
   struct vn_renderer_bo **out_bo)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;
   const uint32_t blob_flags = eden_bo_blob_flags(flags, external_handles);
   const uint64_t aligned_sz = eden_align_page((uint64_t)size);
   uint32_t blob_mem = (blob_flags & EDEN_VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE)
                          ? EDEN_VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST
                          : eden->bo_blob_mem;

   uint64_t cb_in[4] = {
      blob_mem,
      blob_flags,
      mem_id,
      aligned_sz,
   };
   uint64_t cb_out[2] = { 0, 0 };
   uint32_t cb_cnt = 2;

   mtx_lock(&eden->io_mutex);
   kern_return_t kr = IOConnectCallScalarMethod(
      eden->conn, EDEN_SEL_CREATE_BLOB, cb_in, 4, cb_out, &cb_cnt);
   if (kr != KERN_SUCCESS || cb_out[0] == 0) {
      blob_mem = EDEN_VIRTIO_GPU_BLOB_MEM_GUEST;
      cb_in[0] = blob_mem;
      cb_cnt = 2;
      kr = IOConnectCallScalarMethod(
         eden->conn, EDEN_SEL_CREATE_BLOB, cb_in, 4, cb_out, &cb_cnt);
   }
   if (kr != KERN_SUCCESS || cb_out[0] == 0) {
      mtx_unlock(&eden->io_mutex);
      return VK_ERROR_OUT_OF_DEVICE_MEMORY;
   }

   uint32_t res_id = (uint32_t)cb_out[0];
   uint64_t actual_sz = cb_out[1] ? cb_out[1] : aligned_sz;

   uint64_t att_in[2] = { eden->ctx_id, res_id };
   kr = IOConnectCallScalarMethod(eden->conn, EDEN_SEL_ATTACH_RESOURCE,
                                  att_in, 2, NULL, NULL);
   bool attached = (kr == KERN_SUCCESS);
   mtx_unlock(&eden->io_mutex);

   struct eden_bo *bo = util_sparse_array_get(&eden->bo_array, res_id);
   *bo = (struct eden_bo){
      .base = {
         .refcount = VN_REFCOUNT_INIT(1),
         .res_id = res_id,
         .mmap_size = (size_t)actual_sz,
      },
      .blob_mem = blob_mem,
      .blob_flags = blob_flags,
      .attached = attached,
   };

   *out_bo = &bo->base;
   return VK_SUCCESS;
}

/* =========================================================================
 * Submit & Wait operations
 * ========================================================================= */

static VkResult
eden_submit(struct vn_renderer *renderer,
            const struct vn_renderer_submit *submit)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;

   for (uint32_t i = 0; i < submit->batch_count; i++) {
      const struct vn_renderer_submit_batch *batch = &submit->batches[i];
      uint64_t fence_id = 0;

      if (batch->cs_size > 0 && batch->cs_data) {
         uint64_t in[2] = { eden->ctx_id, batch->ring_idx };
         uint64_t out[1] = { 0 };
         uint32_t out_cnt = 1;

         mtx_lock(&eden->io_mutex);
         kern_return_t kr = IOConnectCallMethod(
            eden->conn, EDEN_SEL_SUBMIT_3D_EX,
            in, 2,
            batch->cs_data, batch->cs_size,
            out, &out_cnt,
            NULL, NULL);
         mtx_unlock(&eden->io_mutex);

         if (kr != KERN_SUCCESS) {
            vn_log(eden->instance,
                   "eden SUBMIT_3D_EX failed (kr=0x%x size=%zu)",
                   kr, batch->cs_size);
            return VK_ERROR_DEVICE_LOST;
         }
         fence_id = out[0];
      }

      for (uint32_t j = 0; j < batch->sync_count; j++) {
         struct eden_sync *sync = (struct eden_sync *)batch->syncs[j];
         const uint64_t val = batch->sync_values[j];
         mtx_lock(&sync->mutex);
         if (fence_id != 0) {
            sync->pending_fence = fence_id;
            if (val > sync->pending_value)
               sync->pending_value = val;
         } else {
            if (val > sync->value)
               sync->value = val;
         }
         mtx_unlock(&sync->mutex);
      }
   }

   return VK_SUCCESS;
}

static VkResult
eden_wait(struct vn_renderer *renderer,
          const struct vn_renderer_wait *wait)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;
   const uint32_t timeout_ms = eden_timeout_ns_to_ms(wait->timeout);

   for (uint32_t i = 0; i < wait->sync_count; i++) {
      struct eden_sync *sync = (struct eden_sync *)wait->syncs[i];
      const uint64_t target = wait->sync_values[i];

      mtx_lock(&sync->mutex);
      if (sync->value >= target) {
         mtx_unlock(&sync->mutex);
         if (wait->wait_any)
            return VK_SUCCESS;
         continue;
      }

      uint64_t fence_id = sync->pending_fence;
      mtx_unlock(&sync->mutex);

      if (fence_id != 0) {
         uint64_t completed = 0;
         kern_return_t kr = eden_wait_fence(eden, fence_id, timeout_ms, &completed);
         mtx_lock(&sync->mutex);
         if (completed >= fence_id) {
            if (sync->pending_value > sync->value)
               sync->value = sync->pending_value;
            if (sync->pending_fence == fence_id)
               sync->pending_fence = 0;
         }
         bool reached = (sync->value >= target);
         mtx_unlock(&sync->mutex);

         if (reached) {
            if (wait->wait_any)
               return VK_SUCCESS;
            continue;
         }
         if (kr == kIOReturnTimeout) {
            if (!wait->wait_any)
               return VK_TIMEOUT;
            continue;
         }
         if (kr != KERN_SUCCESS)
            return VK_ERROR_DEVICE_LOST;
      }

      if (!wait->wait_any)
         return VK_TIMEOUT;
   }

   return wait->wait_any && wait->sync_count > 0 ? VK_TIMEOUT : VK_SUCCESS;
}

/* =========================================================================
 * Lifecycle & initialization
 * ========================================================================= */

static void
eden_init_renderer_info(struct eden_renderer *eden)
{
   struct vn_renderer_info *info = &eden->base.info;

   info->pci.vendor_id = EDEN_VIRTGPU_PCI_VENDOR_ID;
   info->pci.device_id = EDEN_VIRTGPU_PCI_DEVICE_ID;
   info->pci.has_bus_info = false;

   info->has_dma_buf_import = false;
   info->has_external_sync = false;
   info->has_implicit_fencing = false;

   const struct virgl_renderer_capset_venus *capset = &eden->capset.data;
   info->wire_format_version = capset->wire_format_version;
   info->vk_xml_version = capset->vk_xml_version;
   info->vk_ext_command_serialization_spec_version =
      capset->vk_ext_command_serialization_spec_version;
   info->vk_mesa_venus_protocol_spec_version =
      capset->vk_mesa_venus_protocol_spec_version;

   STATIC_ASSERT(sizeof(info->vk_extension_mask) >=
                 sizeof(capset->vk_extension_mask1));
   memcpy(info->vk_extension_mask, capset->vk_extension_mask1,
          sizeof(capset->vk_extension_mask1));

   info->max_timeline_count = eden->max_timeline_count;
   if (capset->use_guest_vram)
      info->has_guest_vram = true;
}

static void
eden_destroy(struct vn_renderer *renderer,
             const VkAllocationCallbacks *alloc)
{
   struct eden_renderer *eden = (struct eden_renderer *)renderer;

   vn_renderer_shmem_cache_fini(&eden->shmem_cache);

   if (eden->conn) {
      if (eden->ctx_id) {
         uint64_t in[1] = { eden->ctx_id };
         IOConnectCallScalarMethod(eden->conn, EDEN_SEL_CTX_DESTROY_3D,
                                   in, 1, NULL, NULL);
         eden->ctx_id = 0;
      }
      IOServiceClose(eden->conn);
      eden->conn = 0;
   }

   mtx_destroy(&eden->io_mutex);
   util_sparse_array_finish(&eden->shmem_array);
   util_sparse_array_finish(&eden->bo_array);

   vk_free(alloc, eden);
}

static io_connect_t
eden_open_virtio_gpu(void)
{
   io_connect_t conn = 0;
   io_service_t svc = IOServiceGetMatchingService(
      kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPUAccelerator"));
   if (svc) {
      if (IOServiceOpen(svc, mach_task_self(), 0, &conn) != KERN_SUCCESS)
         conn = 0;
      IOObjectRelease(svc);
      if (conn)
         return conn;
   }

   svc = IOServiceGetMatchingService(
      kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPU"));
   if (svc) {
      if (IOServiceOpen(svc, mach_task_self(), 2, &conn) != KERN_SUCCESS)
         conn = 0;
      IOObjectRelease(svc);
   }
   return conn;
}

static VkResult
eden_init(struct eden_renderer *eden)
{
   util_sparse_array_init(&eden->shmem_array, sizeof(struct eden_shmem), 256);
   util_sparse_array_init(&eden->bo_array, sizeof(struct eden_bo), 256);
   mtx_init(&eden->io_mutex, mtx_plain);

   eden->conn = eden_open_virtio_gpu();
   if (!eden->conn) {
      if (VN_DEBUG(INIT))
         vn_log(eden->instance, "IOVirtIOGPUAccelerator service not found");
      return VK_ERROR_INITIALIZATION_FAILED;
   }

   /* 1. Query negotiated VirtIO-GPU features & ABI version */
   uint64_t feat_out[6] = { 0 };
   uint32_t feat_cnt = 6;
   kern_return_t kr = IOConnectCallScalarMethod(
      eden->conn, EDEN_SEL_GET_FEATURES, NULL, 0, feat_out, &feat_cnt);
   if (kr != KERN_SUCCESS || feat_cnt < 6 || feat_out[5] < 2) {
      if (VN_DEBUG(INIT))
         vn_log(eden->instance, "IOVirtIOGPU GetFeatures unsupported (kr=0x%x)", kr);
      return VK_ERROR_INITIALIZATION_FAILED;
   }

   eden->negotiated_features = feat_out[0];
   eden->offered_features = feat_out[1];
   eden->shm_size = feat_out[2];

   const uint64_t req_feats = EDEN_VIRTIO_GPU_F_VIRGL |
                              EDEN_VIRTIO_GPU_F_RESOURCE_BLOB |
                              EDEN_VIRTIO_GPU_F_CONTEXT_INIT;
   if ((eden->negotiated_features & req_feats) != req_feats) {
      if (VN_DEBUG(INIT)) {
         vn_log(eden->instance,
                "IOVirtIOGPU missing required Venus features (got=0x%llx need=0x%llx)",
                (unsigned long long)eden->negotiated_features,
                (unsigned long long)req_feats);
      }
      return VK_ERROR_INITIALIZATION_FAILED;
   }

   /* 2. Query capsets and verify VIRGL_RENDERER_CAPSET_VENUS (4) is present */
   uint64_t accel_out[4] = { 0 };
   uint32_t accel_cnt = 4;
   kr = IOConnectCallScalarMethod(
      eden->conn, EDEN_SEL_ACCEL_INFO, NULL, 0, accel_out, &accel_cnt);
   if (kr != KERN_SUCCESS || accel_cnt < 2 || accel_out[1] == 0) {
      if (VN_DEBUG(INIT))
         vn_log(eden->instance, "IOVirtIOGPU reports 0 capsets");
      return VK_ERROR_INITIALIZATION_FAILED;
   }
   eden->num_capsets = (uint32_t)accel_out[1];

   bool found_venus = false;
   for (uint32_t i = 0; i < eden->num_capsets; i++) {
      uint64_t ci_in[1] = { i };
      uint64_t ci_out[3] = { 0 };
      uint32_t ci_cnt = 3;
      kr = IOConnectCallScalarMethod(
         eden->conn, EDEN_SEL_GET_CAPSET_INFO, ci_in, 1, ci_out, &ci_cnt);
      if (kr == KERN_SUCCESS && ci_out[0] == VIRGL_RENDERER_CAPSET_VENUS) {
         found_venus = true;
         break;
      }
   }
   if (!found_venus) {
      if (VN_DEBUG(INIT))
         vn_log(eden->instance, "VIRGL_RENDERER_CAPSET_VENUS not advertised");
      return VK_ERROR_INITIALIZATION_FAILED;
   }

   /* 3. Fetch Venus capset payload */
   eden->capset.id = VIRGL_RENDERER_CAPSET_VENUS;
   eden->capset.version = 0;
   uint64_t gc_in[2] = { VIRGL_RENDERER_CAPSET_VENUS, 0 };
   size_t cap_sz = sizeof(eden->capset.data);
   kr = IOConnectCallMethod(eden->conn, EDEN_SEL_GET_CAPSET,
                            gc_in, 2, NULL, 0, NULL, NULL,
                            &eden->capset.data, &cap_sz);
   if (kr != KERN_SUCCESS) {
      if (VN_DEBUG(INIT))
         vn_log(eden->instance, "IOVirtIOGPU GetCapset(VENUS) failed (kr=0x%x)", kr);
      return VK_ERROR_INITIALIZATION_FAILED;
   }

   /* 4. Create VirtIO-GPU 3D context bound to CAPSET_VENUS */
   uint64_t ctx_in[2] = { 0, VIRGL_RENDERER_CAPSET_VENUS };
   uint64_t ctx_out[1] = { 0 };
   uint32_t ctx_cnt = 1;
   kr = IOConnectCallScalarMethod(eden->conn, EDEN_SEL_CTX_CREATE_3D,
                                  ctx_in, 2, ctx_out, &ctx_cnt);
   if (kr != KERN_SUCCESS || ctx_out[0] == 0) {
      if (VN_DEBUG(INIT))
         vn_log(eden->instance, "IOVirtIOGPU CtxCreate3D(VENUS) failed (kr=0x%x)", kr);
      return VK_ERROR_INITIALIZATION_FAILED;
   }
   eden->ctx_id = (uint32_t)ctx_out[0];
   eden->max_timeline_count = 64;
   eden->shmem_blob_mem = EDEN_VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST;
   eden->bo_blob_mem = (eden->shm_size > 0)
                          ? EDEN_VIRTIO_GPU_BLOB_MEM_HOST3D
                          : EDEN_VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST;

   vn_renderer_shmem_cache_init(&eden->shmem_cache, &eden->base,
                                eden_shmem_destroy_now);

   eden_init_renderer_info(eden);

   eden->base.ops.destroy = eden_destroy;
   eden->base.ops.submit = eden_submit;
   eden->base.ops.wait = eden_wait;

   eden->base.shmem_ops.create = eden_shmem_create;
   eden->base.shmem_ops.destroy = eden_shmem_destroy;

   eden->base.bo_ops.create_from_device_memory =
      eden_bo_create_from_device_memory;
   eden->base.bo_ops.create_from_dma_buf = NULL;
   eden->base.bo_ops.destroy = eden_bo_destroy;
   eden->base.bo_ops.export_dma_buf = eden_bo_export_dma_buf;
   eden->base.bo_ops.map = eden_bo_map;
   eden->base.bo_ops.flush = eden_bo_flush;
   eden->base.bo_ops.invalidate = eden_bo_invalidate;

   eden->base.sync_ops.create = eden_sync_create;
   eden->base.sync_ops.create_from_syncobj = NULL;
   eden->base.sync_ops.destroy = eden_sync_destroy;
   eden->base.sync_ops.export_syncobj = NULL;
   eden->base.sync_ops.reset = eden_sync_reset;
   eden->base.sync_ops.read = eden_sync_read;
   eden->base.sync_ops.write = eden_sync_write;

   return VK_SUCCESS;
}

VkResult
vn_renderer_create_eden(struct vn_instance *instance,
                        const VkAllocationCallbacks *alloc,
                        struct vn_renderer **renderer)
{
   struct eden_renderer *eden = vk_zalloc(
      alloc, sizeof(*eden), VN_DEFAULT_ALIGN,
      VK_SYSTEM_ALLOCATION_SCOPE_INSTANCE);
   if (!eden)
      return VK_ERROR_OUT_OF_HOST_MEMORY;

   eden->instance = instance;

   VkResult result = eden_init(eden);
   if (result != VK_SUCCESS) {
      eden_destroy(&eden->base, alloc);
      return result;
   }

   *renderer = &eden->base;
   return VK_SUCCESS;
}
