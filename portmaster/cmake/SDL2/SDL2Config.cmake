# SDL2 from the unpacked arm64 sysroot (Ubuntu 22.04 libsdl2-dev 2.0.20). Ubuntu's own config file
# hard-codes /usr, so the cross build uses this one (SDL2_DIR in toolchain-aarch64.cmake).
set(SDL2_FOUND TRUE)
set(SDL2_INCLUDE_DIRS "${DAVPSP_SYSROOT}/usr/include/SDL2")
if(NOT TARGET SDL2::SDL2)
  add_library(SDL2::SDL2 SHARED IMPORTED)
  set_target_properties(SDL2::SDL2 PROPERTIES
    IMPORTED_LOCATION "${DAVPSP_SYSROOT}/usr/lib/aarch64-linux-gnu/libSDL2-2.0.so.0"
    INTERFACE_INCLUDE_DIRECTORIES "${DAVPSP_SYSROOT}/usr/include/SDL2;${DAVPSP_SYSROOT}/usr/include/aarch64-linux-gnu;${DAVPSP_SYSROOT}/usr/include")
endif()
