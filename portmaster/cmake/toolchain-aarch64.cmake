# Cross build for aarch64 handhelds on Ubuntu 22.04 x86_64 (gcc-aarch64-linux-gnu).
# DAVPSP_SYSROOT: the folder the arm64 SDL2/GLES/EGL/curl packages were unpacked into
# (see portmaster/BUILDING.md). Pass -DDAVPSP_SYSROOT=... or set it in the environment.
if(NOT DAVPSP_SYSROOT)
  set(DAVPSP_SYSROOT "$ENV{DAVPSP_SYSROOT}")
endif()
if(NOT DAVPSP_SYSROOT)
  message(FATAL_ERROR "Set DAVPSP_SYSROOT to the unpacked arm64 sysroot")
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES DAVPSP_SYSROOT)

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
set(CMAKE_FIND_ROOT_PATH ${DAVPSP_SYSROOT} /usr/aarch64-linux-gnu /)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
set(SDL2_DIR ${CMAKE_CURRENT_LIST_DIR}/SDL2)
# Keep pkg-config away from the host's x86_64 packages
set(ENV{PKG_CONFIG_LIBDIR} "${DAVPSP_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:/usr/lib/aarch64-linux-gnu/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "")
include_directories(SYSTEM ${DAVPSP_SYSROOT}/usr/include/aarch64-linux-gnu ${DAVPSP_SYSROOT}/usr/include)
# Wayland headers (Vulkan Wayland WSI, used under ROCKNIX's sway) from the sysroot, never the host's
foreach(_wl CLIENT SERVER EGL CURSOR)
  set(WAYLAND_${_wl}_INCLUDE_DIR "${DAVPSP_SYSROOT}/usr/include" CACHE PATH "" FORCE)
endforeach()
