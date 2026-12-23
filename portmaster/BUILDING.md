# Building the DavPSP PortMaster port

This builds DavPSP for aarch64 Linux handhelds (RK3326, RK3566, H700 and similar) as a PortMaster port, with the malisx2 Vulkan driver bundled for firmwares that have no Vulkan of their own. What the port changes in DavPSP, and how the launch script picks a renderer, is in [port/davpsp/README.md](port/davpsp/README.md).

The build is a cross build on Ubuntu 22.04 x86_64, which also works under WSL2. Use 22.04: the binaries need the glibc of the build system, and 2.35 is the port's baseline.

## 1. Build machine

The cross compiler and build tools:

```bash
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu cmake make git python3
```

Download the arm64 packages for SDL2, GLES/EGL and curl and unpack them into a sysroot folder. Nothing is installed: `apt-get download` only needs arm64 enabled as a package architecture (`sudo dpkg --add-architecture arm64`, plus `ports.ubuntu.com` sources for arm64):

```bash
mkdir -p debs sysroot && cd debs && apt-get download libsdl2-dev:arm64 libsdl2-2.0-0:arm64 libgles-dev:arm64 libgles2:arm64 libegl-dev:arm64 libegl1:arm64 libglvnd0:arm64 libgl-dev:arm64 libgl1:arm64 libglx0:arm64 libcurl4-openssl-dev:arm64 libcurl4:arm64 libvulkan-dev:arm64 libwayland-dev:arm64 libwayland-client0:arm64 libwayland-server0:arm64 libwayland-cursor0:arm64 libwayland-egl1:arm64 && for d in *.deb; do dpkg-deb -x $d ../sysroot; done && cd ..
```

The build links the firmware's own copies of these libraries; the sysroot only provides headers and link stubs. The Wayland packages only provide headers for Vulkan under a Wayland compositor (sway on ROCKNIX): the emulator doesn't link against them.

## 2. The emulator

```bash
git clone --recursive -b malisx2 https://github.com/Ganimoth/DavPSP.git src
```

From the folder that contains `src` and `sysroot`:

```bash
mkdir -p build && cd build && DAVPSP_SYSROOT=$PWD/../sysroot cmake ../src -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/../src/portmaster/cmake/toolchain-aarch64.cmake -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS=-mcpu=cortex-a35 -DCMAKE_CXX_FLAGS=-mcpu=cortex-a35 \
  -DARM64=ON -DUSING_GLES2=ON -DUSING_EGL=OFF -DUSING_FBDEV=ON -DUSING_X11_VULKAN=OFF \
  -DUSE_WAYLAND_WSI=ON -DUSE_VULKAN_DISPLAY_KHR=ON -DUSE_DISCORD=OFF -DHEADLESS=OFF -DUNITTEST=OFF \
  -DUSE_SYSTEM_FFMPEG=OFF -DUSE_SYSTEM_LIBZIP=OFF -DUSE_SYSTEM_ZSTD=OFF -DUSE_SYSTEM_SNAPPY=OFF \
  -DUSE_SYSTEM_FREETYPE=OFF -DUSE_SYSTEM_LIBPNG=OFF -DUSE_CCACHE=OFF \
  -DCMAKE_EXE_LINKER_FLAGS="-L$PWD/../sysroot/usr/lib/aarch64-linux-gnu -Wl,--as-needed -Wl,--unresolved-symbols=ignore-in-shared-libs"
```

`--unresolved-symbols=ignore-in-shared-libs` is needed because the sysroot's libraries depend on many others that aren't unpacked; the firmware has them.

```bash
make -j$(nproc) davpsp
```

The result is `build/davpsp`, plus `build/assets/`. `-mcpu=cortex-a35` tunes for the RK3326, the slowest supported chip; the binary still runs on the others. FFmpeg is linked in statically from DavPSP's own `ffmpeg/linux/aarch64`.

## 3. vkprobe and the libgbm stand-in

From the folder that contains `src` and `sysroot`:

```bash
aarch64-linux-gnu-gcc -O2 -std=c11 -D_GNU_SOURCE -I sysroot/usr/include -o vkprobe.aarch64 src/portmaster/vkprobe/vkprobe.c -ldl
```

```bash
aarch64-linux-gnu-gcc -O2 -shared -fPIC -fvisibility=hidden -Wl,-soname,libgbm.so.1 -o libgbm.so.1 src/portmaster/malisx2/gbm_stub.c -ldl -lpthread
```

## 4. Third-party files

- **malisx2 0.7.3** from https://github.com/bmdhacks/malisx2/releases: `libvulkan_malisx2.so` and `MANIFEST.json` from `malisx2-0.7.3-aarch64.tar.gz` (SHA-256 `4faed12c39a9bd11bde56ec57c94af8fdcaa532017bd7e6e79b82d3ac58da0a9`; the library's is `d4df0e3c55a6ff7c23c1cfd3fc50c2dd73f078671ca8f4193ff3d3f5036299e7`). The port uses its own `malisx2_icd.json` (in `portmaster/malisx2/`), whose library path is relative to the file, instead of the release's, which hard-codes `/storage/malisx2`.
- **libdrm** `libdrm.so.2` from the Ubuntu 22.04 arm64 package `libdrm2_2.4.113-2~ubuntu0.22.04.1`. It is used only on firmwares without one.
- **Vulkan loader** `libvulkan.so.1` 1.4.341, for arm64. The tested copy came from fs2open's prebuilt package (`bin-linux_arm64.tar.gz`, https://github.com/scp-fs2open/scp-prebuilt). It needs to be 1.3.234 or newer, because the launch script relies on `VK_DRIVER_FILES` and `VK_LOADER_LAYERS_DISABLE`.

## 5. The port folder

From the folder that contains `build` and the files above:

```bash
P=port/davpsp && S=src/portmaster && mkdir -p $P/libs.aarch64.vulkan-loader $P/malisx2/libs/drm $P/malisx2/libs/gbm $P/licenses $P/roms
```

```bash
aarch64-linux-gnu-strip -o $P/davpsp.aarch64 build/davpsp && cp -r build/assets $P/ && cp vkprobe.aarch64 $P/ && cp $S/port/DavPSP.sh port/ && cp $S/port/davpsp/* $P/
```

```bash
cp libvulkan_malisx2.so MANIFEST.json $S/malisx2/malisx2_icd.json $P/malisx2/ && cp libdrm.so.2 $P/malisx2/libs/drm/ && cp libgbm.so.1 $P/malisx2/libs/gbm/ && cp libvulkan.so.1 $P/libs.aarch64.vulkan-loader/
```

```bash
cp src/LICENSE.TXT $P/licenses/LICENSE.davpsp.txt && cp src/ffmpeg/COPYING.LGPLv2.1 $P/licenses/LICENSE.FFmpeg-LGPLv2.1.txt
```

Also put the licenses of malisx2 (MIT), the Vulkan loader (Apache-2.0) and libdrm (MIT) into `$P/licenses/`. `cp` gives the files plain permissions: check that `DavPSP.sh`, `davpsp.aarch64` and `vkprobe.aarch64` are executable before zipping `DavPSP.sh` and `davpsp/` from `port/`.
