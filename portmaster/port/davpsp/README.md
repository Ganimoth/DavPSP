# DavPSP for PortMaster (test build)

[DavPSP](https://github.com/djparentx/DavPSP) v1.0.0 (commit `e6e36db`), a PSP emulator forked from PPSSPP 1.20.4 for RK3326 handhelds, packaged as a PortMaster port. It uses the same Vulkan setup as the fs2open handheld port: the firmware's Vulkan driver if it works, otherwise the bundled malisx2 driver, otherwise GLES.

## Install

1. Copy `DavPSP.sh` and the `davpsp/` folder into the firmware's `ports/` folder.
2. Put PSP games (`.iso`, `.cso`, `.chd`, `.pbp`) into `ports/davpsp/roms/`.
3. Start DavPSP from Ports. To start a game directly, pass its path: `DavPSP.sh /path/to/game.iso`.

Settings, saves and save states are in `ports/davpsp/conf/davpsp/PSP/`. The emulator log of the last run is `ports/davpsp/log.txt`. Its first lines say which renderer was picked and why.

## Renderer

Set `DAVPSP_VULKAN` at the top of `DavPSP.sh`, or in the environment:

| Value | Renderer |
|---|---|
| `auto` (default) | The system's Vulkan driver if vkprobe shows it working, else malisx2, else GLES |
| `system` | Only the system's Vulkan driver, else GLES |
| `malisx2` | Only malisx2, else GLES |
| `off` | Always GLES |
| `keep` | Whatever is set in DavPSP's own settings, with the system driver |

If a Vulkan run crashes within 20 seconds of starting, the script runs DavPSP again with GLES. Before each Vulkan run it deletes DavPSP's own list of crashed backends (`conf/davpsp/PSP/SYSTEM/FailedGraphicsBackends.txt`), which would otherwise keep Vulkan off after one crash.

`DAVPSP_VK_DEBUG=1` makes the Vulkan loader log the driver files it finds and why one failed to load.

malisx2 needs Arm's kbase kernel driver (`/dev/mali0`), so it runs on firmwares with the Mali blob kernel (AmberELEC, dArkOS, knulli and muOS on the H700). It doesn't run on panfrost kernels.

## Changes to DavPSP in this build

`patches/0001-vk-khr-display-without-sdl-vulkan.patch`, in `SDL/SDLVulkanGraphicsContext.cpp`. DavPSP presents through `VK_KHR_display` only when SDL2's kmsdrm driver gives it a Vulkan window, which the DavOS SDL2 does. The patch makes it work on other firmwares too:

- If the firmware's SDL2 can't make a Vulkan window (no Vulkan for its video driver, e.g. AmberELEC), a plain window is made for input and Vulkan presents straight to the display.
- With SDL2 drivers that have no window info or aren't kmsdrm (fbdev drivers on the H700), Vulkan presents to the display as well, where malisx2 has its own fbdev mode. Before, DavPSP exited.
- The Vulkan loader is opened as `libvulkan.so.1` before `libvulkan.so`, or from `DAVPSP_VULKAN_LIBRARY` when the script sets it (with malisx2). Before, `libvulkan.so` could pick a firmware loader other than the bundled one (seen on dArkOS, where it aborted with "vkGetPhysicalDeviceProperties2: Invalid physicalDevice").
- With `DAVPSP_VULKAN_CHECKED=1` (set by the script once vkprobe passed), DavPSP skips its own Vulkan test instance. That test loads and unloads the Vulkan loader while the driver stays loaded; on dArkOS with malisx2 the next instance then got an invalid GPU handle.
- The GPU count is checked before DavPSP uses the handles, and its log is line-buffered so that it survives a crash.
- `DAVPSP_VULKAN_API_VERSION` (e.g. `1.1`) caps the Vulkan API version DavPSP asks for; by default it asks for the loader's, 1.4 with the bundled loader. The script doesn't set it: the dArkOS crash it was meant for turned out to be the libmali symbol clash below.
- The Vulkan loader is opened with `RTLD_DEEPBIND`. On Rockchip firmwares the emulator's libEGL/libGLESv2 are the Mali blob (libmali), which also exports `vk*` functions; without it the loader handed out some of libmali's functions, and with malisx2 it aborted with "vkGetPhysicalDeviceProperties2: Invalid physicalDevice". This was the cause of the dArkOS crash.
- With SDL2 drivers DavPSP has no Vulkan surface code for, it presents through `VK_KHR_display` only when no compositor runs (`WAYLAND_DISPLAY` and `DISPLAY` unset); otherwise Vulkan fails cleanly and DavPSP falls back to GLES. Wayland itself (sway on ROCKNIX) is supported: the build has Vulkan Wayland WSI.
- On kmsdrm, DavPSP releases the DRM master held by SDL2, so that a driver presenting through `VK_KHR_display` can set the mode (needed for malisx2 on AmberELEC). If Vulkan fails, it takes the master back for the GLES fallback. `DAVPSP_DRM_DROP_MASTER=0` turns this off.

## Folder

```
DavPSP.sh                         launch script
davpsp/
  davpsp.aarch64                  the emulator (PPSSPPSDL), built for glibc 2.35, tuned for Cortex-A35
  assets/                         DavPSP's assets (UI, fonts, shaders, flash0)
  vkprobe.aarch64                 checks a Vulkan driver before it is used
  libs.aarch64.vulkan-loader/     Vulkan loader 1.4.341, on the library path with malisx2 only
  malisx2/                        malisx2 0.7.3 with a relative driver file, libdrm and a libgbm stand-in
  roms/                           your PSP games
  conf/                           settings and saves, made on first start
  licenses/
  patches/
```

The emulator links the firmware's SDL2, GLES/EGL and libcurl (`libcurl.so.4`, used by the Download Cheats button).

## Building

Cross build on Ubuntu 22.04 x86_64. The steps, from the arm64 sysroot to the zipped port folder, are in `portmaster/BUILDING.md` on the `malisx2` branch of https://github.com/Ganimoth/DavPSP.

## Licenses

DavPSP and PPSSPP are GPL-2.0-or-later. malisx2 is MIT, its Mesa parts MIT. The Vulkan loader is Apache-2.0, libdrm MIT. See `licenses/`.
