#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-upstream-opengl.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for:
#   1. EdenOS unified Vulkan 1.3 ICD loader (/usr/lib/libvulkan.1.dylib +
#      /usr/lib/libvulkan.dylib) + IOSurface external-memory helper API
#      (auto-selects $EDEN_VK_ICD -> Venus -> Lavapipe -> SwiftShader).
#   2. Upstream Mesa 3D (MIT License) with:
#      - Vulkan 1.3 VirtIO-GPU Venus ICD (/usr/lib/libvulkan_virtio.dylib)
#        backed by vn_renderer_eden.c over IOVirtIOGPUAccelUserClient.
#      - Gallium Zink (pointing at /usr/lib/libvulkan.1.dylib) + softpipe
#        fallback and EGL surfaceless, staged into
#        OpenGL.framework/Versions/A/Libraries/.
#   3. Thin Apple OpenGL.framework ABI wrapper + libGL.dylib re-export.
#
# Usage: tools/build-upstream-opengl.sh [--arch arm64|amd64|both] [--clean] [--from-source]
set -euo pipefail
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
elif [ -x /usr/local/bin/brew ]; then # probe
    BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/opt/bison/bin:$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALL_DIR="$THIRD_PARTY/tarballs"
. "$ROOT/tools/lib/prebuilt-cache.sh"
PYLIB="$THIRD_PARTY/.mesa-pylib"
PYBIN_DIR="$THIRD_PARTY/.mesa-bin"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

MESA_VER="${MESA_VER:-24.3.4}"
MESA_TARBALL="$TARBALL_DIR/mesa-${MESA_VER}.tar.xz"
MESA_SRC="$THIRD_PARTY/mesa-${MESA_VER}"
MESA_PATCH_DIR="$ROOT/tools/patches/mesa-${MESA_VER}"
FW_LIBS_REL="System/Library/Frameworks/OpenGL.framework/Versions/A/Libraries"
FW_LIBS_PREFIX="/${FW_LIBS_REL}"

ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            CLEAN_BUILD=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

pick_python() {
    local py
    for py in /usr/bin/python3 ${BREW_PREFIX:+"$BREW_PREFIX/bin/python3.12" "$BREW_PREFIX/bin/python3"} "$(command -v python3 2>/dev/null || true)"; do
        if [ -x "$py" ] && "$py" -c "import xml.etree.ElementTree as ET; ET.fromstring('<a/>')" >/dev/null 2>&1; then
            echo "$py"
            return 0
        fi
    done
    echo "FAIL: no python3 with working xml.etree.ElementTree / pyexpat found" >&2
    exit 1
}

PY_BIN=$(pick_python)

setup_meson_tools() {
    mkdir -p "$TARBALL_DIR" "$PYLIB" "$PYBIN_DIR"

    fetch_pypi_pure() {
        local pkg="$1" ver="$2"
        local url
        url=$(curl -fsSL "https://pypi.org/pypi/${pkg}/${ver}/json" | "$PY_BIN" -c '
import json, sys
d = json.load(sys.stdin)
for u in d["urls"]:
    if u["packagetype"] == "bdist_wheel" and "none-any.whl" in u["filename"]:
        print(u["url"]); sys.exit(0)
for u in d["urls"]:
    if u["packagetype"] == "sdist":
        print(u["url"]); sys.exit(0)
sys.exit(1)
')
        local fname="$TARBALL_DIR/$(basename "$url")"
        if [ ! -f "$fname" ]; then
            echo "[fetch] $pkg $ver -> $(basename "$fname")"
            curl -fL --retry 3 -o "$fname" "$url"
        fi
        case "$fname" in
            *.whl)
                "$PY_BIN" -c "import zipfile, sys; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])" "$fname" "$PYLIB"
                ;;
            *)
                local tmpd="$THIRD_PARTY/.tmp-$pkg"
                rm -rf "$tmpd" && mkdir -p "$tmpd"
                tar -xzf "$fname" -C "$tmpd" --strip-components=1
                [ -d "$tmpd/lib/yaml" ] && cp -R "$tmpd/lib/yaml" "$PYLIB/"
                [ -d "$tmpd/src/markupsafe" ] && cp -R "$tmpd/src/markupsafe" "$PYLIB/"
                rm -rf "$tmpd"
                ;;
        esac
    }

    if [ ! -d "$PYLIB/mesonbuild" ]; then
        fetch_pypi_pure meson 1.7.0
        fetch_pypi_pure Mako 1.3.9
        fetch_pypi_pure MarkupSafe 3.0.2
        fetch_pypi_pure PyYAML 6.0.2
        fetch_pypi_pure packaging 24.2
    fi

    cat > "$PYLIB/meson-cli.py" <<'PY'
import sys
from mesonbuild import mesonmain
sys.exit(mesonmain.main())
PY

    ln -sf "$PY_BIN" "$PYBIN_DIR/python3"
    if [ -n "$BREW_PREFIX" ] && [ -x "$BREW_PREFIX/opt/bison/bin/bison" ]; then
        ln -sf "$BREW_PREFIX/opt/bison/bin/bison" "$PYBIN_DIR/bison"
    elif command -v bison >/dev/null 2>&1; then
        ln -sf "$(command -v bison)" "$PYBIN_DIR/bison"
    fi
    if command -v ninja >/dev/null 2>&1; then
        ln -sf "$(command -v ninja)" "$PYBIN_DIR/ninja"
    fi
    export PATH="$PYBIN_DIR:/usr/bin:/bin:/usr/sbin:/sbin${BREW_PREFIX:+:$BREW_PREFIX/bin}"
}

fetch_and_patch_mesa() {
    mkdir -p "$TARBALL_DIR"
    if [ ! -f "$MESA_TARBALL" ]; then
        echo "[fetch] Downloading Mesa ${MESA_VER}..."
        curl -fL --retry 3 -o "$MESA_TARBALL" \
            "https://archive.mesa3d.org/mesa-${MESA_VER}.tar.xz"
    fi
    if [ ! -f "$MESA_SRC/meson.build" ]; then
        echo "[extract] Extracting Mesa ${MESA_VER} -> $MESA_SRC"
        rm -rf "$MESA_SRC"
        mkdir -p "$MESA_SRC"
        tar -xJf "$MESA_TARBALL" -C "$MESA_SRC" --strip-components=1
    fi

    # Copy EdenOS Venus renderer implementation idempotently into Mesa tree
    if [ ! -f "$MESA_PATCH_DIR/vn_renderer_eden.c" ]; then
        echo "FAIL: missing $MESA_PATCH_DIR/vn_renderer_eden.c" >&2
        exit 1
    fi
    cp -f "$MESA_PATCH_DIR/vn_renderer_eden.c" "$MESA_SRC/src/virtio/vulkan/vn_renderer_eden.c"

    # Minimal EdenOS Darwin portability patches (idempotent):
    # 1. Enable DRI2/surfaceless EGL on Darwin without Linux KMS/DRM.
    # 2. Allow Zink on Darwin without MoltenVK, pointing at EdenOS's unified
    #    Vulkan 1.3 ICD loader /usr/lib/libvulkan.1.dylib.
    # 3. Enable Mesa Venus (vulkan-drivers=virtio) on Darwin using
    #    vn_renderer_eden.c over IOVirtIOGPUAccelUserClient (no libdrm).
    "$PY_BIN" - "$MESA_SRC" <<'PY'
import os, sys

src = sys.argv[1]

def patch(rel, old, new, desc):
    p = os.path.join(src, rel)
    s = open(p, encoding="utf-8").read()
    if new in s:
        return
    if old not in s:
        raise RuntimeError(f"Expected snippet not found in {rel} ({desc})")
    s = s.replace(old, new, 1)
    open(p, "w", encoding="utf-8").write(s)
    print(f"[patch] {rel}: {desc}")

def patch_any(rel, olds, new, desc):
    p = os.path.join(src, rel)
    s = open(p, encoding="utf-8").read()
    if new in s:
        return
    for old in olds:
        if old in s:
            s = s.replace(old, new, 1)
            open(p, "w", encoding="utf-8").write(s)
            print(f"[patch] {rel}: {desc}")
            return
    raise RuntimeError(f"None of expected snippets found in {rel} ({desc})")

patch(
    "meson.build",
    "if with_gallium and system_has_kms_drm",
    "if with_gallium and (system_has_kms_drm or host_machine.system() == 'darwin')",
    "enable EGL surfaceless DRI on Darwin",
)
patch(
    "src/meson.build",
    "if system_has_kms_drm or with_gallium_virgl\n  subdir('virtio')",
    "if system_has_kms_drm or with_gallium_virgl or with_virtio_vk\n  subdir('virtio')",
    "enable src/virtio subdir when virtio Vulkan ICD (Venus) is enabled on Darwin",
)
patch(
    "src/gallium/drivers/zink/meson.build",
    "if host_machine.system() == 'darwin'\n",
    "if host_machine.system() == 'darwin' and get_option('moltenvk-dir') != ''\n",
    "allow Zink on Darwin without MoltenVK",
)
patch_any(
    "src/gallium/drivers/zink/zink_screen.c",
    [
        '#define VK_LIBNAME "libvulkan.1.dylib"',
        '#define VK_LIBNAME "/usr/lib/libvk_swiftshader.dylib"',
    ],
    '#define VK_LIBNAME "/usr/lib/libvulkan.1.dylib"',
    "point Zink Vulkan loader to EdenOS unified /usr/lib/libvulkan.1.dylib",
)
patch(
    "src/gallium/drivers/zink/zink_screen.c",
    'util_dl_open(VK_LIBNAME)',
    'util_dl_open((getenv("EDEN_VK_ICD_PATH") && getenv("EDEN_VK_ICD_PATH")[0]) ? getenv("EDEN_VK_ICD_PATH") : VK_LIBNAME)',
    "support EDEN_VK_ICD_PATH override",
)
patch(
    "src/gallium/drivers/zink/zink_screen.c",
    'screen->vk_GetDeviceProcAddr = (PFN_vkGetDeviceProcAddr)util_dl_get_proc_address(screen->loader_lib, "vkGetDeviceProcAddr");',
    'screen->vk_GetDeviceProcAddr = (PFN_vkGetDeviceProcAddr)util_dl_get_proc_address(screen->loader_lib, "vkGetDeviceProcAddr");\n   if (!screen->vk_GetDeviceProcAddr && screen->vk_GetInstanceProcAddr)\n      screen->vk_GetDeviceProcAddr = (PFN_vkGetDeviceProcAddr)screen->vk_GetInstanceProcAddr(VK_NULL_HANDLE, "vkGetDeviceProcAddr");',
    "resolve vkGetDeviceProcAddr via vkGetInstanceProcAddr for direct Vulkan ICD",
)
for rel in (
    "src/gallium/drivers/zink/zink_screen.c",
    "src/gallium/drivers/zink/zink_instance.py",
    "src/gallium/drivers/zink/zink_resource.c",
):
    patch(
        rel,
        '#ifdef __APPLE__\n#include "MoltenVK/mvk_vulkan.h"',
        '#if defined(__APPLE__) && !defined(EDEN_NO_MOLTENVK)\n#include "MoltenVK/mvk_vulkan.h"',
        "guard MoltenVK header under EDEN_NO_MOLTENVK",
    )

# Venus Darwin / EdenOS patches
patch_any(
    "src/virtio/vulkan/vn_common.h",
    [
        """static inline pid_t
vn_gettid(void)
{
#if DETECT_OS_ANDROID
   return gettid();
#else
   return syscall(SYS_gettid);
#endif
}""",
        """static inline pid_t
vn_gettid(void)
{
#if DETECT_OS_ANDROID
   return gettid();
#elif DETECT_OS_DARWIN
   uint64_t tid = 0;
   pthread_threadid_np(NULL, &tid);
   return (pid_t)tid;
#else
   return syscall(SYS_gettid);
#endif
}""",
    ],
    """static inline pid_t
vn_gettid(void)
{
#if DETECT_OS_ANDROID
   return gettid();
#elif defined(__APPLE__)
   uint64_t tid = 0;
   pthread_threadid_np(NULL, &tid);
   return (pid_t)tid;
#else
   return syscall(SYS_gettid);
#endif
}""",
    "use pthread_threadid_np in vn_gettid on Darwin",
)

patch(
    "src/virtio/vulkan/vn_renderer.h",
    """VkResult
vn_renderer_create_virtgpu(struct vn_instance *instance,
                           const VkAllocationCallbacks *alloc,
                           struct vn_renderer **renderer);""",
    """VkResult
vn_renderer_create_virtgpu(struct vn_instance *instance,
                           const VkAllocationCallbacks *alloc,
                           struct vn_renderer **renderer);

VkResult
vn_renderer_create_eden(struct vn_instance *instance,
                        const VkAllocationCallbacks *alloc,
                        struct vn_renderer **renderer);""",
    "declare vn_renderer_create_eden in vn_renderer.h",
)

patch(
    "src/virtio/vulkan/vn_physical_device.c",
    """   if (physical_dev->renderer_extensions.EXT_external_memory_dma_buf) {
      physical_dev->external_memory.renderer_handle_type =
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

#if DETECT_OS_ANDROID
      physical_dev->external_memory.supported_handle_types |=
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
#else  /* DETECT_OS_ANDROID */
      physical_dev->external_memory.supported_handle_types =
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT |
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
#endif /* DETECT_OS_ANDROID */
   }""",
    """   if (physical_dev->renderer_extensions.EXT_external_memory_dma_buf ||
       physical_dev->instance->renderer->info.has_dma_buf_import) {
      physical_dev->external_memory.renderer_handle_type =
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;

#if DETECT_OS_ANDROID
      physical_dev->external_memory.supported_handle_types |=
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
#else  /* DETECT_OS_ANDROID */
      physical_dev->external_memory.supported_handle_types =
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT |
         VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
#endif /* DETECT_OS_ANDROID */
   }""",
    "enable external memory handle types for EdenOS Venus on Darwin",
)

patch(
    "src/virtio/vulkan/vn_physical_device.c",
    """   /* see vn_physical_device_init_external_memory */
   if (physical_dev->external_memory.renderer_handle_type ==
       VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT) {
      const struct vk_device_extension_table *renderer_exts =
         &physical_dev->renderer_extensions;
      return renderer_exts->EXT_image_drm_format_modifier &&
             renderer_exts->EXT_queue_family_foreign;
   }""",
    """   /* see vn_physical_device_init_external_memory */
   if (physical_dev->external_memory.renderer_handle_type ==
       VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT) {
      if (physical_dev->instance->renderer->info.has_dma_buf_import)
         return true;
      const struct vk_device_extension_table *renderer_exts =
         &physical_dev->renderer_extensions;
      return renderer_exts->EXT_image_drm_format_modifier &&
             renderer_exts->EXT_queue_family_foreign;
   }""",
    "enable KHR_external_memory_fd / EXT_external_memory_dma_buf for EdenOS Venus",
)

patch(
    "src/virtio/vulkan/vn_device.c",
    """   if (app_exts->KHR_external_memory_fd ||
       app_exts->EXT_external_memory_dma_buf || has_wsi) {
      if (physical_dev->external_memory.renderer_handle_type ==
          VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT) {
         if (!app_exts->EXT_external_memory_dma_buf) {
            extra_exts[extra_count++] =
               VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME;
         }
         if (!app_exts->KHR_external_memory_fd) {
            extra_exts[extra_count++] =
               VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
         }
      }
   }""",
    """   if (app_exts->KHR_external_memory_fd ||
       app_exts->EXT_external_memory_dma_buf || has_wsi) {
      if (physical_dev->renderer_extensions.EXT_external_memory_dma_buf &&
          physical_dev->external_memory.renderer_handle_type ==
          VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT) {
         if (!app_exts->EXT_external_memory_dma_buf) {
            extra_exts[extra_count++] =
               VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME;
         }
         if (!app_exts->KHR_external_memory_fd) {
            extra_exts[extra_count++] =
               VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
         }
      } else {
         if (app_exts->EXT_external_memory_dma_buf) {
            block_exts[block_count++] =
               VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME;
         }
         if (app_exts->KHR_external_memory_fd) {
            block_exts[block_count++] =
               VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
         }
      }
   }""",
    "block host-absent external_memory_dma_buf/fd on macOS SHM Venus hosts",
)

patch_any(
    "src/virtio/vulkan/vn_renderer.h",
    [
        """   return vn_renderer_create_virtgpu(instance, alloc, renderer);""",
        """#if DETECT_OS_DARWIN
   return vn_renderer_create_eden(instance, alloc, renderer);
#else
   return vn_renderer_create_virtgpu(instance, alloc, renderer);
#endif""",
    ],
    """#if defined(__APPLE__)
   return vn_renderer_create_eden(instance, alloc, renderer);
#else
   return vn_renderer_create_virtgpu(instance, alloc, renderer);
#endif""",
    "route vn_renderer_create to vn_renderer_create_eden on Darwin",
)

patch(
    "src/virtio/vulkan/vn_renderer_vtest.c",
    """   sock = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);""",
    """#ifdef SOCK_CLOEXEC
   sock = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
#else
   sock = socket(AF_UNIX, SOCK_STREAM, 0);
#endif""",
    "guard SOCK_CLOEXEC in vn_renderer_vtest.c on Darwin",
)

patch(
    "src/virtio/vulkan/meson.build",
    """  'vn_renderer_virtgpu.c',
  'vn_renderer_vtest.c',""",
    """  'vn_renderer_vtest.c',
)

if host_machine.system() == 'darwin'
  libvn_files += files('vn_renderer_eden.c')
else
  libvn_files += files('vn_renderer_virtgpu.c')
endif

libvn_files += files(""",
    "swap vn_renderer_virtgpu.c for vn_renderer_eden.c on Darwin",
)

patch(
    "src/vulkan/util/vk_entrypoints_gen.py",
    """#if !defined(_MSC_VER) && defined(VK_ENTRY_USE_WEAK)
#define VK_ENTRY_WEAK __attribute__ ((weak))""",
    """#if defined(__APPLE__) && defined(VK_ENTRY_USE_WEAK)
#define VK_ENTRY_WEAK __attribute__ ((weak_import))
#elif !defined(_MSC_VER) && defined(VK_ENTRY_USE_WEAK)
#define VK_ENTRY_WEAK __attribute__ ((weak))""",
    "use weak_import for optional Vulkan entrypoints on Darwin",
)

patch_any(
    "src/virtio/vulkan/meson.build",
    [
        """  link_args : [vulkan_icd_link_args, ld_args_bsymbolic, ld_args_gc_sections],""",
        """  link_args : [vulkan_icd_link_args, ld_args_bsymbolic, ld_args_gc_sections,
               host_machine.system() == 'darwin' ? ['-framework', 'IOKit', '-framework', 'CoreFoundation'] : []],""",
    ],
    """  link_args : [vulkan_icd_link_args, ld_args_bsymbolic, ld_args_gc_sections,
               host_machine.system() == 'darwin' ? ['-framework', 'IOKit', '-framework', 'CoreFoundation', '-Wl,-undefined,dynamic_lookup'] : []],""",
    "link IOKit, CoreFoundation, and weak-import lookup for Venus ICD on Darwin",
)
PY
}

stage_vulkan_headers_arch() {
    local arch="$1"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    mkdir -p "$sysroot/usr/include/vulkan" "$sysroot/usr/include/eden"
    # Without a Mesa checkout these came with the prebuilt archive.
    if [ -d "$MESA_SRC/include/vulkan" ]; then
        cp -f "$MESA_SRC/include/vulkan/"*.h "$sysroot/usr/include/vulkan/"
    fi
    if [ -d "$MESA_SRC/include/vk_video" ]; then
        mkdir -p "$sysroot/usr/include/vk_video"
        cp -f "$MESA_SRC/include/vk_video/"*.h "$sysroot/usr/include/vk_video/"
    fi
    cp -f "$ROOT/Libraries/VulkanLoader/eden_vk_loader.h" "$sysroot/usr/include/eden/"
    cp -f "$ROOT/Libraries/VulkanLoader/eden_vk_iosurface.h" "$sysroot/usr/include/eden/"
}

build_vulkan_loader_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local obj_dir="$THIRD_PARTY/vulkan-loader-build-$arch"
    mkdir -p "$obj_dir" "$sysroot/usr/lib" "$sysroot/usr/share/vulkan/icd.d"

    stage_vulkan_headers_arch "$arch"

    local c_flags=(
        -arch "$clang_arch"
        -mmacosx-version-min="$min_ver"
        -isysroot "$HOST_SDK"
        -O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations
        -fPIC
        -I"$sysroot/usr/include"
        -I"$ROOT/include"
        -I"$ROOT/Libraries/VulkanLoader"
    )

    echo "[vulkan-loader-$arch] Compiling unified Vulkan 1.3 ICD loader + IOSurface bridge..."
    /usr/bin/clang "${c_flags[@]}" -c "$ROOT/Libraries/VulkanLoader/eden_vk_loader.c" -o "$obj_dir/eden_vk_loader.o"
    /usr/bin/clang "${c_flags[@]}" -c "$ROOT/Libraries/VulkanLoader/eden_vk_iosurface.c" -o "$obj_dir/eden_vk_iosurface.o"

    /usr/bin/clang \
        -arch "$clang_arch" \
        -mmacosx-version-min="$min_ver" \
        -dynamiclib \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -install_name "/usr/lib/libvulkan.1.dylib" \
        -compatibility_version 1.0.0 -current_version 1.3.0 \
        "$obj_dir/eden_vk_loader.o" "$obj_dir/eden_vk_iosurface.o" \
        -framework IOKit -framework CoreFoundation -lSystem \
        -o "$sysroot/usr/lib/libvulkan.1.dylib"

    ln -sf "libvulkan.1.dylib" "$sysroot/usr/lib/libvulkan.dylib"
    codesign --force --sign - "$sysroot/usr/lib/libvulkan.1.dylib" 2>/dev/null || true

    # Stage ICD manifests for tooling/discovery
    cat > "$sysroot/usr/share/vulkan/icd.d/virtio_icd.json" <<'EOF'
{
    "file_format_version": "1.0.0",
    "ICD": {
        "library_path": "/usr/lib/libvulkan_virtio.dylib",
        "api_version": "1.3.296"
    }
}
EOF
    cat > "$sysroot/usr/share/vulkan/icd.d/swiftshader_icd.json" <<'EOF'
{
    "file_format_version": "1.0.0",
    "ICD": {
        "library_path": "/usr/lib/libvk_swiftshader.dylib",
        "api_version": "1.3.0"
    }
}
EOF
}

compile_mesa_arch() {
    local arch="$1" clang_arch="$2" meson_cpu_family="$3" meson_cpu="$4" min_ver="$5"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local mesa_build="$THIRD_PARTY/mesa-build-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$mesa_build"
    fi

    local need_build=1
    if [ -f "$mesa_build/src/egl/libEGL.1.dylib" ] && \
       [ -f "$mesa_build/src/gallium/targets/dri/libgallium-${MESA_VER}.dylib" ] && \
       [ -f "$mesa_build/src/mapi/shared-glapi/libglapi.0.dylib" ] && \
       [ -f "$mesa_build/src/virtio/vulkan/libvulkan_virtio.dylib" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$mesa_build/src/virtio/vulkan/libvulkan_virtio.dylib" 2>/dev/null || true)
        if [ "$cur_arch" = "$clang_arch" ]; then
            echo "[mesa-$arch] Reusing existing Mesa ${MESA_VER} build ($cur_arch)"
            need_build=0
        fi
    fi

    if [ "$need_build" -eq 1 ]; then
        rm -rf "$mesa_build"
        mkdir -p "$mesa_build"

        local c_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -DEDEN_NO_MOLTENVK"
        local ld_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -Wl,-syslibroot,$sysroot -F$sysroot/System/Library/Frameworks -L$sysroot/usr/lib -L$sysroot/usr/lib/system -lc++"
        local extra_meson=()

        if [ "$arch" = "amd64" ]; then
            local cross_file="$mesa_build/cross-x86_64.ini"
            cat > "$cross_file" <<EOF
[binaries]
c = '/usr/bin/clang'
cpp = '/usr/bin/clang++'
objc = '/usr/bin/clang'
objcpp = '/usr/bin/clang++'
ar = '/usr/bin/ar'
strip = '/usr/bin/strip'
pkgconfig = '/usr/bin/false'

[built-in options]
c_args = ['-arch', 'x86_64', '-mmacosx-version-min=$min_ver', '-isysroot', '$HOST_SDK', '-O2', '-DEDEN_NO_MOLTENVK']
cpp_args = ['-arch', 'x86_64', '-mmacosx-version-min=$min_ver', '-isysroot', '$HOST_SDK', '-O2', '-DEDEN_NO_MOLTENVK']
c_link_args = ['-arch', 'x86_64', '-mmacosx-version-min=$min_ver', '-Wl,-syslibroot,$sysroot', '-F$sysroot/System/Library/Frameworks', '-L$sysroot/usr/lib', '-L$sysroot/usr/lib/system', '-lc++']
cpp_link_args = ['-arch', 'x86_64', '-mmacosx-version-min=$min_ver', '-Wl,-syslibroot,$sysroot', '-F$sysroot/System/Library/Frameworks', '-L$sysroot/usr/lib', '-L$sysroot/usr/lib/system', '-lc++']

[host_machine]
system = 'darwin'
cpu_family = '$meson_cpu_family'
cpu = '$meson_cpu'
endian = 'little'
EOF
            extra_meson=(--cross-file "$cross_file")
        fi

        echo "[mesa-$arch] Configuring Mesa ${MESA_VER} (Venus Vulkan ICD + Zink + softpipe + EGL surfaceless)..."
        PKG_CONFIG_LIBDIR="$sysroot/usr/lib/pkgconfig" \
        PKG_CONFIG_PATH="" \
        CFLAGS="$c_flags" \
        CXXFLAGS="$c_flags" \
        LDFLAGS="$ld_flags" \
        CC="/usr/bin/clang" \
        CXX="/usr/bin/clang++" \
        OBJC="/usr/bin/clang" \
        OBJCXX="/usr/bin/clang++" \
        PYTHONPATH="$PYLIB" \
        "$PY_BIN" "$PYLIB/meson-cli.py" setup "$mesa_build" "$MESA_SRC" \
            ${extra_meson[@]+"${extra_meson[@]}"} \
            --buildtype=release \
            --prefix="$FW_LIBS_PREFIX" \
            --libdir=. \
            -Dplatforms= \
            -Degl=enabled \
            -Dglx=disabled \
            -Dopengl=true \
            -Dgles1=disabled \
            -Dgles2=disabled \
            -Dgallium-drivers=zink,softpipe \
            -Dvulkan-drivers=virtio \
            -Dllvm=disabled \
            -Dglvnd=disabled \
            -Dshared-glapi=enabled \
            -Dxmlconfig=disabled \
            -Dzstd=disabled \
            -Dshader-cache=disabled \
            -Dmoltenvk-dir= \
            -Dbuild-tests=false

        echo "[mesa-$arch] Compiling Mesa ${MESA_VER} with ninja -j${JOBS}..."
        PYTHONPATH="$PYLIB" ninja -C "$mesa_build" -j"$JOBS"
    fi

    echo "[mesa-$arch] Staging Mesa Venus ICD + OpenGL libraries into $sysroot..."
    local stage_dir="$sysroot/$FW_LIBS_REL"
    mkdir -p "$stage_dir" "$sysroot/usr/lib"

    install -m 0755 "$mesa_build/src/virtio/vulkan/libvulkan_virtio.dylib" "$sysroot/usr/lib/libvulkan_virtio.dylib"
    install_name_tool \
        -id "/usr/lib/libvulkan_virtio.dylib" \
        "$sysroot/usr/lib/libvulkan_virtio.dylib"
    codesign --force --sign - "$sysroot/usr/lib/libvulkan_virtio.dylib" 2>/dev/null || true

    install -m 0755 "$mesa_build/src/mapi/shared-glapi/libglapi.0.dylib" "$stage_dir/libglapi.0.dylib"
    install -m 0755 "$mesa_build/src/gallium/targets/dri/libgallium-${MESA_VER}.dylib" "$stage_dir/libgallium-${MESA_VER}.dylib"
    install -m 0755 "$mesa_build/src/egl/libEGL.1.dylib" "$stage_dir/libEGL.1.dylib"

    # Rewrite @rpath install names to exact Apple OpenGL.framework/Versions/A/Libraries paths
    install_name_tool \
        -id "$FW_LIBS_PREFIX/libglapi.0.dylib" \
        "$stage_dir/libglapi.0.dylib"

    install_name_tool \
        -id "$FW_LIBS_PREFIX/libgallium-${MESA_VER}.dylib" \
        -change "@rpath/libglapi.0.dylib" "$FW_LIBS_PREFIX/libglapi.0.dylib" \
        "$stage_dir/libgallium-${MESA_VER}.dylib"

    install_name_tool \
        -id "$FW_LIBS_PREFIX/libEGL.1.dylib" \
        -change "@rpath/libgallium-${MESA_VER}.dylib" "$FW_LIBS_PREFIX/libgallium-${MESA_VER}.dylib" \
        -change "@rpath/libglapi.0.dylib" "$FW_LIBS_PREFIX/libglapi.0.dylib" \
        "$stage_dir/libEGL.1.dylib"

    ln -sf "libEGL.1.dylib" "$stage_dir/libEGL.dylib"
    ln -sf "libglapi.0.dylib" "$stage_dir/libglapi.dylib"

    # Ad-hoc sign staged dylibs for clean Mach-O loading
    for lib in libglapi.0.dylib "libgallium-${MESA_VER}.dylib" libEGL.1.dylib; do
        codesign --force --sign - "$stage_dir/$lib" 2>/dev/null || true
    done
}

build_mesa_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local meson_cpu_family="aarch64"
    local meson_cpu="aarch64"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        meson_cpu_family="x86_64"
        meson_cpu="x86_64"
        min_ver="10.15"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local mesa_build="$THIRD_PARTY/mesa-build-$arch"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }
    # SwiftShader is an optional last-resort fallback and is not built from this tree.
    [ -f "$sysroot/usr/lib/libvk_swiftshader.dylib" ] || \
        echo "note: no libvk_swiftshader.dylib in sysroot; Vulkan will not have the SwiftShader fallback"

    local pkg have_prebuilt=0
    pkg=$(prebuilt_pkg_name mesa "$MESA_VER" "$arch" "$RECIPE")
    if prebuilt_try_restore "$pkg" "$BUILD_ROOT"; then
        have_prebuilt=1
    else
        CLEAN_BUILD=1 # never cache leftovers of an older recipe under this one's hash
        setup_meson_tools
        fetch_and_patch_mesa
    fi

    # Build Vulkan loader first so headers and /usr/lib/libvulkan.1.dylib are staged
    build_vulkan_loader_arch "$arch"

    if [ "$have_prebuilt" -eq 0 ]; then
        compile_mesa_arch "$arch" "$clang_arch" "$meson_cpu_family" "$meson_cpu" "$min_ver"
    fi

    local stage_dir="$sysroot/$FW_LIBS_REL"
    echo "[mesa-$arch] Building thin Apple OpenGL.framework wrapper..."
    build_opengl_framework_arch "$arch"

    echo "[mesa-$arch] Verifying lipo -archs, otool -D, and otool -L..."
    local staged=(
        "$sysroot/usr/lib/libvulkan.1.dylib"
        "$sysroot/usr/lib/libvulkan_virtio.dylib"
        "$sysroot/System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL"
        "$stage_dir/libEGL.1.dylib"
        "$stage_dir/libgallium-${MESA_VER}.dylib"
        "$stage_dir/libglapi.0.dylib"
        "$stage_dir/libGL.dylib"
    )
    local b la id deps dep
    for b in "${staged[@]}"; do
        la=$(lipo -archs "$b")
        if [ "$la" != "$clang_arch" ]; then
            echo "FAIL: $b lipo -archs=$la (expected $clang_arch)" >&2
            exit 1
        fi
        id=$(otool -D "$b" | tail -n 1)
        deps=$(otool -L "$b" | tail -n +2 | awk '{print $1}')
        for dep in $deps; do
            case "$dep" in
                /opt/homebrew/*|/usr/local/*|/Users/*)
                    echo "FAIL: $b links forbidden host path $dep" >&2
                    exit 1
                    ;;
            esac
            if [ ! -e "$sysroot$dep" ]; then
                echo "FAIL: $b links $dep which is missing from $sysroot" >&2
                exit 1
            fi
        done
        printf "  OK  %-72s arch=%-6s id=%s\n" "${b#$sysroot}" "$la" "$id"
    done

    if [ "$have_prebuilt" -eq 0 ]; then
        prebuilt_pack_paths "$pkg" "$BUILD_ROOT" "sysroot-$arch/usr/lib/libvulkan_virtio.dylib" \
            "sysroot-$arch/usr/include/vulkan" "sysroot-$arch/usr/include/vk_video" \
            "sysroot-$arch/$FW_LIBS_REL/libEGL*" "sysroot-$arch/$FW_LIBS_REL/libgallium-*" \
            "sysroot-$arch/$FW_LIBS_REL/libglapi*"
    fi
}

build_opengl_framework_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local fw_dir="$sysroot/System/Library/Frameworks/OpenGL.framework"
    local ver_a="$fw_dir/Versions/A"
    local libs_dir="$ver_a/Libraries"
    local obj_dir="$THIRD_PARTY/opengl-fw-build-$arch"
    mkdir -p "$ver_a/Headers" "$ver_a/PrivateHeaders" "$ver_a/Resources" "$ver_a/Modules" "$libs_dir" "$obj_dir"

    # Stage headers first so <OpenGL/...> resolves from EdenOS OpenGL.framework
    cp -f "$ROOT/Frameworks/OpenGL/Info.plist" "$ver_a/Resources/Info.plist"
    for h in "$ROOT/Frameworks/OpenGL/include"/*.h; do
        [ -f "$h" ] && cp -f "$h" "$ver_a/Headers/"
    done
    ln -sfn "A" "$fw_dir/Versions/Current"
    ln -sfn "Versions/Current/Headers" "$fw_dir/Headers"

    local c_flags=(
        -arch "$clang_arch"
        -mmacosx-version-min="$min_ver"
        -F"$sysroot/System/Library/Frameworks"
        -isysroot "$HOST_SDK"
        -O2 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations
        -fPIC
        -I"$ROOT/Frameworks/OpenGL/include"
    )

    /usr/bin/clang "${c_flags[@]}" -c "$ROOT/Frameworks/OpenGL/OpenGL.c" -o "$obj_dir/OpenGL.o"
    /usr/bin/clang "${c_flags[@]}" -c "$ROOT/Frameworks/OpenGL/gl_dispatch.c" -o "$obj_dir/gl_dispatch.o"

    /usr/bin/clang \
        -arch "$clang_arch" \
        -mmacosx-version-min="$min_ver" \
        -dynamiclib \
        -Wl,-syslibroot,"$sysroot" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -install_name "/System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL" \
        -compatibility_version 1.0.0 -current_version 1.0.0 \
        "$obj_dir/OpenGL.o" "$obj_dir/gl_dispatch.o" \
        "$libs_dir/libEGL.1.dylib" \
        -lSystem \
        -o "$ver_a/OpenGL"

    codesign --force --sign - "$ver_a/OpenGL" 2>/dev/null || true

    # Build Apple-compatible libGL.dylib re-exporting OpenGL.framework
    cat > "$obj_dir/libgl_stub.c" <<'EOF'
void _eden_libgl_anchor(void) {}
EOF
    /usr/bin/clang -arch "$clang_arch" -mmacosx-version-min="$min_ver" -isysroot "$HOST_SDK" \
        -O2 -fPIC -c "$obj_dir/libgl_stub.c" -o "$obj_dir/libgl_stub.o"
    /usr/bin/clang \
        -arch "$clang_arch" \
        -mmacosx-version-min="$min_ver" \
        -dynamiclib \
        -Wl,-syslibroot,"$sysroot" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -install_name "$FW_LIBS_PREFIX/libGL.dylib" \
        -compatibility_version 1.0.0 -current_version 1.0.0 \
        "$obj_dir/libgl_stub.o" \
        -Wl,-reexport_library,"$ver_a/OpenGL" \
        -lSystem \
        -o "$libs_dir/libGL.dylib"
    codesign --force --sign - "$libs_dir/libGL.dylib" 2>/dev/null || true

    # Copy headers and Info.plist
    cp -f "$ROOT/Frameworks/OpenGL/Info.plist" "$ver_a/Resources/Info.plist"
    for h in "$ROOT/Frameworks/OpenGL/include"/*.h; do
        [ -f "$h" ] && cp -f "$h" "$ver_a/Headers/"
    done

    # Ensure standard macOS framework symlinks
    ln -sfn "A" "$fw_dir/Versions/Current"
    ln -sfn "Versions/Current/OpenGL" "$fw_dir/OpenGL"
    ln -sfn "Versions/Current/Headers" "$fw_dir/Headers"
    ln -sfn "Versions/Current/Libraries" "$fw_dir/Libraries"
    ln -sfn "Versions/Current/Resources" "$fw_dir/Resources"
}

RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-upstream-opengl.sh" "@$MESA_PATCH_DIR")
for arch in $ARCHES; do
    build_mesa_arch "$arch"
done

echo "=== build-upstream-opengl.sh DONE (arch=$ARCH_MODE, Mesa=${MESA_VER}) ==="
