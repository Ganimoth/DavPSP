# DavPSP Changelog - built from PPSSPP v1.20.4

## Performance
- GPU command processing on its own thread, running in parallel with CPU emulation (Vulkan)
- Short display list updates run on the CPU thread instead of waking the GPU thread
- Faster GPU list updates
- Smaller GPU memory blocks to reduce stutter
- Clock polling loops skipped: the CPU idles to the next event (frame pacing spins, e.g. Dante's Inferno)
- Faster framebuffer rebinds when a pass returns to the same framebuffer
- Texture cache hashes unreliable textures at most once per frame
- Texture cache invalidation no longer walks every cached texture
- Audio time-stretch: underruns stretch the audio instead of crackling

## Speed (ARM64 JIT)
- More VFPU instructions compiled instead of interpreted:
  - vf2i variants, vsge/vslt (also with prefixes), ll
  - svl.q/svr.q, vscmp
  - vh2f/vf2h
- vsin, vcos, vexp2, vlog2, vasin called directly
- Faster VFPU sort instructions on ARM64

## Display
- Vulkan rotation for portrait panels in landscape housings
- Vulkan: lines drawn by the GPU instead of expanded on the CPU
- Fixed clipping with 270° rotation
- Fixed window size on handhelds
- Fullscreen by default
- Mouse cursor hidden
- Vulkan is the default renderer, 1x resolution

## Settings
- Force 30 FPS option, on by default
  - Gran Turismo uses the game's own 222 MHz mode
  - Cheats named for 30 FPS enable it
- Download cheats button (CWCheat-Database-Plus), with progress; downloads are imported automatically
- Cheats imported from the database when a game has none
- HTTPS downloads on Linux
- Show CPU Usage and Show GPU Usage overlay options: frame times and thread load
- Defaults:
  - Cheats on
  - Auto frame skip on
  - Depth rasterization off
  - IO timing: host
  - Anisotropic filtering off
  - Replace textures off
  - Spline quality: low
  - Skip GPU readback: mode 1
  - Nickname: DAVPSP

## Fixes
- FMV stutter
- Audio no longer muted on secondary instances

## Controls
- Built-in R36S mapping: Select + button combos for pause, save state and load state
- Built-in controller database for RK3326 handhelds

## Changes
- Renamed to DavPSP (binary, window title, file outputs), credited as based on PPSSPP
- Config and memory stick in ~/.config/davpsp
- Save states in PSP/DAVPSP_STATE
- Removed the "Check for new versions" setting
