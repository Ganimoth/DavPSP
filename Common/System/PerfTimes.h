// Copyright (c) 2026- DavPSP Project, based on PPSSPP.

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.0 or later versions.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License 2.0 for more details.

// A copy of the GPL 2.0 should have been included with the program.
// If not, see http://www.gnu.org/licenses/

#pragma once

// DavPSP: render thread clock and present count for the CPU/GPU overlay.
// Written by the GPU backends (Common), read by Core/PerfCounters. Header only,
// so Common does not need to link against Core.

#include <atomic>
#include <cstdint>

#ifndef _WIN32
#include <pthread.h>
#include <time.h>
#endif

namespace perf {

// Presented frames (vkQueuePresentKHR / SDL_GL_SwapWindow), render thread.
inline std::atomic<uint32_t> g_presentCount{ 0 };
// CPU clock of the render thread, -1 when it has no thread of its own.
inline std::atomic<int> g_renderClock{ -1 };

inline void AddPresent() {
	g_presentCount.fetch_add(1, std::memory_order_relaxed);
}

// Call on the thread that does the rendering work.
inline void RegisterRenderThread() {
#ifndef _WIN32
	clockid_t cid;
	if (pthread_getcpuclockid(pthread_self(), &cid) == 0)
		g_renderClock.store((int)cid, std::memory_order_relaxed);
#endif
}

inline void UnregisterRenderThread() {
	g_renderClock.store(-1, std::memory_order_relaxed);
}

}  // namespace perf
