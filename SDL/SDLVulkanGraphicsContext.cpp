#include "ppsspp_config.h"
#include "Core/Config.h"
#include "Core/ConfigValues.h"
#include "Common/System/System.h"
#include "Common/System/NativeApp.h"
#include "Common/System/Display.h"
#include "Common/GPU/thin3d.h"
#include "Common/GPU/thin3d_create.h"
#include "Common/GPU/Vulkan/VulkanRenderManager.h"
#include "Common/Data/Text/Parsers.h"
#include "GPU/Vulkan/VulkanUtil.h"

#include "Core/System.h"
#if PPSSPP_PLATFORM(MAC)
#include "SDL2/SDL_vulkan.h"
#else
#include "SDL_vulkan.h"
#endif
#include "SDLVulkanGraphicsContext.h"

#if defined(VK_USE_PLATFORM_METAL_EXT)
#include "SDLCocoaMetalLayer.h"
#endif

#if defined(VK_USE_PLATFORM_DISPLAY_KHR)
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <vector>
#include <dirent.h>
#include <unistd.h>
#include <sys/ioctl.h>

// Handheld port: SDL2's kmsdrm driver opens the DRM device and becomes DRM master. A Vulkan driver that
// presents through VK_KHR_display (malisx2 on DRM firmwares) must set the mode itself, so the master
// has to be handed over. SDL2 only does that for its own Vulkan windows, and some firmwares' SDL2 has
// no Vulkan. The ioctl numbers are DRM's own (drm.h), so libdrm isn't needed.
#define HH_DRM_IOCTL_SET_MASTER  _IO('d', 0x1e)
#define HH_DRM_IOCTL_DROP_MASTER _IO('d', 0x1f)

static std::vector<int> g_droppedDrmFds;

static void DropSdlDrmMaster() {
	const char *env = getenv("DAVPSP_DRM_DROP_MASTER");
	if (env && !strcmp(env, "0"))
		return;
	const char *driver = SDL_GetCurrentVideoDriver();
	if (!driver || strcasecmp(driver, "kmsdrm") != 0)
		return;
	DIR *dir = opendir("/proc/self/fd");
	if (!dir)
		return;
	while (struct dirent *ent = readdir(dir)) {
		int fd = atoi(ent->d_name);
		if (fd <= 2 || fd == dirfd(dir))
			continue;
		char link[64], target[256];
		snprintf(link, sizeof(link), "/proc/self/fd/%d", fd);
		ssize_t len = readlink(link, target, sizeof(target) - 1);
		if (len <= 0)
			continue;
		target[len] = '\0';
		if (strncmp(target, "/dev/dri/card", 13) != 0)
			continue;
		if (ioctl(fd, HH_DRM_IOCTL_DROP_MASTER, 0) == 0) {
			fprintf(stderr, "DavPSP: released DRM master on SDL2's display fd %d (%s)\n", fd, target);
			g_droppedDrmFds.push_back(fd);
		}
	}
	closedir(dir);
}

static void RestoreSdlDrmMaster() {
	for (int fd : g_droppedDrmFds) {
		if (ioctl(fd, HH_DRM_IOCTL_SET_MASTER, 0) == 0)
			fprintf(stderr, "DavPSP: took DRM master back on fd %d for the GL fallback\n", fd);
	}
	g_droppedDrmFds.clear();
}
#endif

#ifdef _DEBUG
static const bool g_Validate = true;
#else
static const bool g_Validate = false;
#endif

bool SDLVulkanGraphicsContext::Init(SDL_Window *&window, int x, int y, int w, int h, int mode, std::string *error_message) {
	bool ok = InitInternal(window, x, y, w, h, mode, error_message);
#if defined(VK_USE_PLATFORM_DISPLAY_KHR)
	if (!ok)
		RestoreSdlDrmMaster();
#endif
	return ok;
}

bool SDLVulkanGraphicsContext::InitInternal(SDL_Window *&window, int x, int y, int w, int h, int mode, std::string *error_message) {
	bool forceDisplay = false;
	window = SDL_CreateWindow("Initializing Vulkan...", x, y, w, h, mode);
#if defined(VK_USE_PLATFORM_DISPLAY_KHR)
	if (!window) {
		// Handheld port: the firmware's SDL2 has no Vulkan for this video driver. Make a plain window
		// for input and present straight to the display with VK_KHR_display.
		fprintf(stderr, "SDL can't make a Vulkan window (%s): presenting through VK_KHR_display\n", SDL_GetError());
		window = SDL_CreateWindow("Initializing Vulkan...", x, y, w, h, mode & ~SDL_WINDOW_VULKAN);
		forceDisplay = true;
	}
	if (window)
		DropSdlDrmMaster();
#endif
	if (!window) {
		fprintf(stderr, "Error creating SDL window: %s\n", SDL_GetError());
		exit(1);
	}

	init_glslang();

	g_LogOptions.breakOnError = true;
	g_LogOptions.breakOnWarning = true;
	g_LogOptions.msgBoxOnError = false;

	Version gitVer(PPSSPP_GIT_VERSION);

	std::string errorStr;
	if (!VulkanLoad(&errorStr)) {
		*error_message = "Failed to load Vulkan driver library: ";
		(*error_message) += errorStr;
		return false;
	}

	vulkan_ = new VulkanContext();

	VulkanContext::CreateInfo info{};
	InitVulkanCreateInfoFromConfig(&info);
	if (VK_SUCCESS != vulkan_->CreateInstance(info)) {
		*error_message = vulkan_->InitError();
		delete vulkan_;
		vulkan_ = nullptr;
		return false;
	}

	int deviceNum = vulkan_->GetPhysicalDeviceByName(g_Config.sVulkanDevice);
	if (deviceNum < 0) {
		deviceNum = vulkan_->GetBestPhysicalDevice();
		if (!g_Config.sVulkanDevice.empty())
			g_Config.sVulkanDevice = vulkan_->GetPhysicalDeviceProperties(deviceNum).properties.deviceName;
	}

	if (vulkan_->CreateDevice(deviceNum) != VK_SUCCESS) {
		*error_message = vulkan_->InitError();
		delete vulkan_;
		vulkan_ = nullptr;
		return false;
	}

	vulkan_->SetCbGetDrawSize([window]() {
		int w=1,h=1;
		SDL_Vulkan_GetDrawableSize(window, &w, &h);
		return VkExtent2D {(uint32_t)w, (uint32_t)h};
	});

	SDL_SysWMinfo sys_info{};
	SDL_VERSION(&sys_info.version); //Set SDL version
	if (!SDL_GetWindowWMInfo(window, &sys_info)) {
#if defined(VK_USE_PLATFORM_DISPLAY_KHR)
		// Handheld port: fbdev video drivers (e.g. "mali" on the H700) have no WM info
		fprintf(stderr, "No SDL window wm info (%s): presenting through VK_KHR_display\n", SDL_GetError());
		forceDisplay = true;
#else
		fprintf(stderr, "Error getting SDL window wm info: %s\n", SDL_GetError());
		exit(1);
#endif
	}
#if defined(VK_USE_PLATFORM_DISPLAY_KHR)
	if (forceDisplay)
		sys_info.subsystem = SDL_SYSWM_KMSDRM;
#endif
	switch (sys_info.subsystem) {
	case SDL_SYSWM_X11:
#if defined(VK_USE_PLATFORM_XLIB_KHR)
		vulkan_->InitSurface(WINDOWSYSTEM_XLIB, (void*)sys_info.info.x11.display,
				(void *)(intptr_t)sys_info.info.x11.window);
#elif defined(VK_USE_PLATFORM_XCB_KHR)
		vulkan_->InitSurface(WINDOWSYSTEM_XCB, (void*)XGetXCBConnection(sys_info.info.x11.display),
				(void *)(intptr_t)sys_info.info.x11.window);
#endif
		break;
#if defined(VK_USE_PLATFORM_WAYLAND_KHR)
	case SDL_SYSWM_WAYLAND:
		vulkan_->InitSurface(WINDOWSYSTEM_WAYLAND, (void*)sys_info.info.wl.display, (void *)sys_info.info.wl.surface);
		break;
#endif
#if defined(VK_USE_PLATFORM_METAL_EXT)
#if PPSSPP_PLATFORM(MAC)
	case SDL_SYSWM_COCOA:
		vulkan_->InitSurface(WINDOWSYSTEM_METAL_EXT, makeWindowMetalCompatible(sys_info.info.cocoa.window), nullptr);
		break;
#else
	case SDL_SYSWM_UIKIT:
		vulkan_->InitSurface(WINDOWSYSTEM_METAL_EXT, makeWindowMetalCompatible(sys_info.info.uikit.window), nullptr);
		break;
#endif
#endif
#if defined(VK_USE_PLATFORM_DISPLAY_KHR)
	case SDL_SYSWM_KMSDRM:
		/*
		There is no problem passing null for the next two arguments, and reinit will be called later
		huangzihan china
		*/
		vulkan_->InitSurface(WINDOWSYSTEM_DISPLAY, nullptr, nullptr);
		break;
#endif
	default:
#if defined(VK_USE_PLATFORM_DISPLAY_KHR)
		// Handheld port: any other SDL2 driver without a compositor (fbdev): present to the display.
		// Under a compositor the display belongs to it, so VK_KHR_display can't work: fail cleanly, and
		// DavPSP falls back to GLES (e.g. a Wayland window in a build without Wayland WSI).
		if (getenv("WAYLAND_DISPLAY") || getenv("DISPLAY")) {
			fprintf(stderr, "Vulkan subsystem %d is not supported by this build, and a compositor owns the display\n", sys_info.subsystem);
			*error_message = "Vulkan window system not supported by this build";
			vulkan_->DestroyDevice();
			vulkan_->DestroyInstance();
			delete vulkan_;
			vulkan_ = nullptr;
			return false;
		}
		fprintf(stderr, "Vulkan subsystem %d: presenting through VK_KHR_display\n", sys_info.subsystem);
		vulkan_->InitSurface(WINDOWSYSTEM_DISPLAY, nullptr, nullptr);
#else
		fprintf(stderr, "Vulkan subsystem %d not supported\n", sys_info.subsystem);
		exit(1);
#endif
		break;
	}

	bool useMultiThreading = g_Config.bRenderMultiThreading;
	if (g_Config.iInflightFrames == 1) {
		useMultiThreading = false;
	}
	draw_ = Draw::T3DCreateVulkanContext(vulkan_, useMultiThreading);

	VkPresentModeKHR presentMode = ConfigPresentModeToVulkan(draw_);
	if (!vulkan_->InitSwapchain(presentMode)) {
		*error_message = vulkan_->InitError();
		Shutdown();
		return false;
	}

	SetGPUBackend(GPUBackend::VULKAN);
	bool success = draw_->CreatePresets();
	_assert_(success);
	draw_->HandleEvent(Draw::Event::GOT_BACKBUFFER, vulkan_->GetBackbufferWidth(), vulkan_->GetBackbufferHeight());

	renderManager_ = (VulkanRenderManager *)draw_->GetNativeObject(Draw::NativeObject::RENDER_MANAGER);
	renderManager_->SetInflightFrames(g_Config.iInflightFrames);
	return true;
}

void SDLVulkanGraphicsContext::Shutdown() {
	if (draw_)
		draw_->HandleEvent(Draw::Event::LOST_BACKBUFFER, vulkan_->GetBackbufferWidth(), vulkan_->GetBackbufferHeight());
	delete draw_;
	draw_ = nullptr;
	vulkan_->WaitUntilQueueIdle();
	vulkan_->DestroySwapchain();
	vulkan_->DestroySurface();
	vulkan_->DestroyDevice();
	vulkan_->DestroyInstance();
	delete vulkan_;
	vulkan_ = nullptr;
	finalize_glslang();
}

void SDLVulkanGraphicsContext::Resize() {
	draw_->HandleEvent(Draw::Event::LOST_BACKBUFFER, vulkan_->GetBackbufferWidth(), vulkan_->GetBackbufferHeight());
	// NOTE: Removing DestroySwapchain here causes a double re-create on MacOS with MoltenVK, for some reason.
	// It's like passing on oldSwapchain doesn't really work as expected.
	vulkan_->DestroySwapchain();
	VkPresentModeKHR presentMode = ConfigPresentModeToVulkan(draw_);
	vulkan_->InitSwapchain(presentMode);
	draw_->HandleEvent(Draw::Event::GOT_BACKBUFFER, vulkan_->GetBackbufferWidth(), vulkan_->GetBackbufferHeight());
}

void SDLVulkanGraphicsContext::Poll() {
	// Check for existing swapchain to avoid issues during shutdown.
	if (vulkan_->GetSwapchain() && renderManager_->NeedsSwapchainRecreate()) {
		Resize();
	}
}
