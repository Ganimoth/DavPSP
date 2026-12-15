# DavPSP

**DavPSP** is a Sony PlayStation Portable (PSP) emulator for RK3326 handhelds (R36S and similar) running DavOS.

## Fork notice

DavPSP is a distinct, modified fork of [PPSSPP](https://github.com/hrydgard/ppsspp), based on PPSSPP 1.20.4. It is not affiliated with or endorsed by the PPSSPP project.

Modified by djparentx, December 2026. Changes from PPSSPP are documented below and in [CHANGELOG.md](CHANGELOG.md).

## License

DavPSP is licensed under the GNU General Public License v2.0 or later, the same license as PPSSPP. See [LICENSE](LICENSE).

Original emulator created by Henrik Rydgård, with additional contributions from the PPSSPP developers and contributors. Credit for the original emulator goes to its authors.

## Requirements

- RK3326-based handheld (R36S and similar)
- Vulkan-capable graphics driver

## Configuration and storage

DavPSP uses its own configuration and storage directories, separate from PPSSPP:

- **Configuration and memory stick:** `~/.config/davpsp`
- **Save states:** `PSP/DAVPSP_STATE`

## Changes

### Performance
- GPU command processing runs on its own thread, in parallel with CPU emulation (Vulkan).
- Short display list updates execute on the CPU thread instead of waking the GPU thread.
- Faster GPU display list updates.
- Smaller GPU memory blocks to reduce stuttering.
- Clock polling loops skipped, allowing the CPU to idle until the next scheduled event.
- Faster framebuffer rebinds when returning to the same framebuffer.
- Texture cache hashes unreliable textures at most once per frame.
- Texture cache invalidation no longer walks every cached texture.
- Audio time-stretch: audio underruns stretch playback instead of producing crackling.

### Speed (ARM64 JIT)
- More VFPU instructions compiled instead of interpreted:
  - vf2i variants, vsge/vslt (including prefixed variants), ll
  - svl.q/svr.q, vscmp
  - vh2f/vf2h
- vsin, vcos, vexp2, vlog2 and vasin called directly.
- Faster VFPU sort instructions on ARM64.

### Display
- Vulkan rotation for portrait panels in landscape handheld housings.
- Vulkan draws lines directly on the GPU instead of expanding them on the CPU.
- Fixed clipping with 270° display rotation.
- Fixed window sizing on handhelds.
- Fullscreen enabled by default.
- Mouse cursor hidden.
- Vulkan is the default renderer, at 1x resolution.

### Settings
- Force 30 FPS option, enabled by default.
  - Gran Turismo uses the game's own 222 MHz mode.
  - Cheats named for 30 FPS automatically enable the option.
- Added Download Cheats button using CWCheat-Database-Plus, with download progress and automatic cheat importing.
- Cheats are automatically imported from the database when a game has none.
- HTTPS downloads supported on Linux.
- Added Show CPU Usage and Show GPU Usage overlays, displaying frame times and thread load.

**Default settings:**
- Cheats: On
- Auto frame skip: On
- Depth rasterization: Off
- IO timing: Host
- Anisotropic filtering: Off
- Replace textures: Off
- Spline quality: Low
- Skip GPU readback: Mode 1
- Nickname: DAVPSP

### Fixes
- Fixed FMV stuttering.
- Fixed audio being muted when running secondary instances.

### Controls
- Built-in R36S control mapping.
- Select + button combinations for pause, save state and load state.
- Built-in controller database for RK3326 handhelds.

### Changes
- Renamed to DavPSP throughout, including the binary, window title and generated files.
- Configuration and memory stick moved to `~/.config/davpsp`.
- Save states stored in `PSP/DAVPSP_STATE`.
- Removed the Check for New Versions setting.PPSSPP - a fast and portable PSP emulator
