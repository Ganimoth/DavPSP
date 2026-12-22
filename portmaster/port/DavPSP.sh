#!/bin/bash
# DavPSP (PPSSPP 1.20.4 fork) for PortMaster, with the malisx2 Vulkan fallback from the fs2open port.
# Optional first argument: a PSP game (ISO/CSO/CHD/PBP) to start directly.

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"

get_controls

GAMEDIR="/$directory/ports/davpsp"
cd "$GAMEDIR"

> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

export LD_LIBRARY_PATH="$GAMEDIR/libs.${DEVICE_ARCH}:$LD_LIBRARY_PATH"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
# Settings, saves and states stay in the port folder: conf/davpsp/PSP/...
export XDG_CONFIG_HOME="$GAMEDIR/conf"
mkdir -p "$GAMEDIR/conf/davpsp/PSP/SYSTEM" "$GAMEDIR/roms"

# First run: open the game browser on the port's roms folder
INI="$GAMEDIR/conf/davpsp/PSP/SYSTEM/ppsspp.ini"
if [ ! -f "$INI" ]; then
  printf '[General]\nCurrentDirectory = %s\n' "$GAMEDIR/roms" > "$INI"
fi

# --- Settings -------------------------------------------------------------------------------------
# DAVPSP_VULKAN    auto (default): the system's Vulkan driver, else malisx2, else GLES
#                  system / malisx2: only that driver, else GLES
#                  off: always GLES;  keep: whatever is set in DavPSP's own settings
# DAVPSP_VK_DEBUG  1: the Vulkan loader logs which drivers it finds and loads
DAVPSP_VULKAN=${DAVPSP_VULKAN:-auto}

# --- Renderer selection ---------------------------------------------------------------------------
# A Vulkan driver is only used once vkprobe has shown it working here, with the setup the emulator
# would get: a driver file on the system proves nothing (e.g. dArkOS ships the Mali blob's Vulkan also
# with kernels it doesn't run on). DavPSP itself also falls back to GLES if Vulkan fails to start.
RENDERER_ARGS="--graphics=gles"
RENDERER_NAME="GLES"

# Whether the system has a library: in a folder already on LD_LIBRARY_PATH (firmwares add their own,
# e.g. /opt/muos/extra/lib or /usr/lib/compat), in the usual folders, or in the linker's cache.
# The port's own folders don't count.
have_lib() {
  local dir IFS=:
  for dir in $LD_LIBRARY_PATH /usr/lib /usr/lib64 /lib /lib64 /usr/lib/aarch64-linux-gnu /lib/aarch64-linux-gnu; do
    case "$dir" in ""|"$GAMEDIR"|"$GAMEDIR"/*) continue ;; esac
    [ -e "$dir/$1" ] && return 0
  done
  command -v ldconfig >/dev/null 2>&1 && ldconfig -p 2>/dev/null | grep -qE "^[[:space:]]+$1 " && return 0
  return 1
}

# The environment for each Vulkan driver. Each succeeds only if the driver can be tried at all.
setup_system_vulkan() {
  have_lib libvulkan.so.1 || { echo "davpsp: system Vulkan: no Vulkan loader on the system"; return 1; }
  # Mesa's device_select layer isn't needed next to a vendor driver. Other implicit layers stay:
  # on ROCKNIX, Wayland swapchains come from Arm's vulkan-wsi-layer
  export VK_LOADER_LAYERS_DISABLE='VK_LAYER_MESA_device_select'
}

# malisx2 drives the GPU through Arm's kbase kernel driver (/dev/mali0), not panfrost/panthor
setup_malisx2() {
  [ -f "$GAMEDIR/malisx2/malisx2_icd.json" ] || { echo "davpsp: malisx2: not in the port folder"; return 1; }
  [ -e /dev/mali0 ] || { echo "davpsp: malisx2: no /dev/mali0 (kernel doesn't run kbase)"; return 1; }
  # The bundled Vulkan loader lives in its own folder, kept off the library path unless malisx2 is
  # used. The firmware may have none, or one too old for the variables below.
  local loader_dir="$GAMEDIR/libs.aarch64.vulkan-loader"
  [ -f "$loader_dir/libvulkan.so.1" ] || { echo "davpsp: malisx2: libs.aarch64.vulkan-loader/libvulkan.so.1 is missing"; return 1; }
  # Only malisx2, for this process: the loader ignores the system's drivers and implicit layers
  export VK_DRIVER_FILES="$GAMEDIR/malisx2/malisx2_icd.json"
  export VK_ICD_FILENAMES="$VK_DRIVER_FILES"
  unset VK_ADD_DRIVER_FILES
  export VK_LOADER_LAYERS_DISABLE='~implicit~'
  # malisx2 links libdrm and libgbm. Framebuffer-only firmwares (knulli, muOS on the H700) have neither,
  # others keep GBM inside the Mali blob (AmberELEC): the bundled ones stand in only where the
  # system has no such file, and the libgbm stand-in forwards to the system's GBM when it finds one.
  # (have_lib runs before the loader folder goes on the path, so the bundled loader can't count.)
  local drm_missing=0 gbm_missing=0
  have_lib libdrm.so.2 || drm_missing=1
  have_lib libgbm.so.1 || gbm_missing=1
  export LD_LIBRARY_PATH="$loader_dir:$LD_LIBRARY_PATH"
  # DavPSP opens exactly this loader, the one vkprobe checks, not a firmware loader found by another name
  export DAVPSP_VULKAN_LIBRARY="$loader_dir/libvulkan.so.1"
  [ $drm_missing = 1 ] && export LD_LIBRARY_PATH="$GAMEDIR/malisx2/libs/drm:$LD_LIBRARY_PATH"
  [ $gbm_missing = 1 ] && export LD_LIBRARY_PATH="$GAMEDIR/malisx2/libs/gbm:$LD_LIBRARY_PATH"
  return 0
}

# Runs vkprobe in the environment set up so far. Without a compositor DavPSP presents straight to the
# display (VK_KHR_display), so the GPU must have one; under Wayland or X11 that's the compositor's job.
probe_vulkan() {
  local probe="$GAMEDIR/vkprobe.aarch64" args="" out
  [ -x "$probe" ] || { echo "davpsp: $1: vkprobe.aarch64 is missing, can't check it"; return 1; }
  [ -z "$WAYLAND_DISPLAY$DISPLAY" ] && args="--display"
  if command -v timeout >/dev/null 2>&1; then
    out=$(timeout 20 "$probe" $args 2>/dev/null)
  else
    out=$("$probe" $args 2>/dev/null)
  fi
  local rc=$?
  echo "davpsp: $1: ${out:-vkprobe failed without an answer (exit $rc)}"
  return $rc
}

# Probes a driver in a subshell, so a failed candidate leaves nothing behind; applies it if it works
try_vulkan() {
  local name="$1" setup="$2"
  ( $setup && probe_vulkan "$name" ) || return 1
  $setup >/dev/null
  # vkprobe has checked this driver: DavPSP skips its own test instance
  export DAVPSP_VULKAN_CHECKED=1
  RENDERER_ARGS="--graphics=vulkan"
  RENDERER_NAME="Vulkan ($name)"
  return 0
}

case "$DAVPSP_VULKAN" in
  system)  try_vulkan "system Vulkan" setup_system_vulkan ;;
  malisx2) try_vulkan "malisx2" setup_malisx2 ;;
  off) ;;
  keep)    RENDERER_ARGS=""; RENDERER_NAME="from DavPSP's settings (system Vulkan driver)" ;;
  *)       try_vulkan "system Vulkan" setup_system_vulkan || try_vulkan "malisx2" setup_malisx2 ;;
esac
echo "davpsp: renderer $RENDERER_NAME"

# --- Diagnostics ----------------------------------------------------------------------------------
[ "$DAVPSP_VK_DEBUG" = "1" ] && export VK_LOADER_DEBUG=error,warn,info,driver
echo "davpsp: CFW $CFW_NAME, device $DEVICE_NAME, ${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}"
echo "davpsp: LD_LIBRARY_PATH=$LD_LIBRARY_PATH"
# The emulator links the firmware's SDL2, GLES/EGL and libcurl: say which one is missing, if any
for lib in libSDL2-2.0.so.0 libGLESv2.so.2 libEGL.so.1 libcurl.so.4; do
  have_lib $lib || echo "davpsp: WARNING: the firmware has no $lib, the emulator won't start"
done

# --- Run ------------------------------------------------------------------------------------------
# gptokeyb only provides the hotkey exit; DavPSP reads the controller itself through SDL2
$GPTOKEYB "davpsp.aarch64" &

pm_platform_helper "$GAMEDIR/davpsp.aarch64"

# DavPSP skips a backend that once crashed at startup (PSP/SYSTEM/FailedGraphicsBackends.txt). The
# script has just checked Vulkan with vkprobe and reruns with GLES itself after a crash, so the
# Vulkan it picked is always tried.
FAILED_BACKENDS="$GAMEDIR/conf/davpsp/PSP/SYSTEM/FailedGraphicsBackends.txt"
if [ "$RENDERER_ARGS" = "--graphics=vulkan" ] && [ -f "$FAILED_BACKENDS" ]; then
  echo "davpsp: clearing DavPSP's failed backends list ($(cat "$FAILED_BACKENDS"))"
  rm -f "$FAILED_BACKENDS"
fi

START=$(date +%s)
./davpsp.aarch64 $RENDERER_ARGS "$@"
EXIT=$?
echo "davpsp: exited with code $EXIT"

# DavPSP falls back to GLES by itself when Vulkan reports an error, but not when the Vulkan driver or
# loader crashes. A Vulkan run killed by a signal within 20 seconds is run again with GLES.
if [ "$RENDERER_ARGS" = "--graphics=vulkan" ] && [ $EXIT -ge 128 ] && [ $(( $(date +%s) - START )) -lt 20 ]; then
  echo "davpsp: Vulkan crashed at startup, running again with GLES"
  unset VK_DRIVER_FILES VK_ICD_FILENAMES VK_LOADER_LAYERS_DISABLE DAVPSP_VULKAN_LIBRARY DAVPSP_VULKAN_CHECKED DAVPSP_VULKAN_API_VERSION
  ./davpsp.aarch64 --graphics=gles "$@"
  echo "davpsp: exited with code $?"
fi

pm_finish
