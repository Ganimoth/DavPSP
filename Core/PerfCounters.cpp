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

#include <algorithm>
#include <chrono>

#ifndef _WIN32
#include <time.h>
#endif

#include "Common/System/PerfTimes.h"
#include "Core/PerfCounters.h"
#include "Core/System.h"

namespace perf {

using Clock = std::chrono::steady_clock;

static constexpr double UPDATE_INTERVAL_MS = 1000.0;

// Interval accumulators
static bool started;
static Clock::time_point intervalStart;
static Clock::time_point lastFlip;
static bool haveLastFlip;
static unsigned int hostFrames, vblanks;
static float minFrameAcc, avgFrameAcc, maxFrameAcc;
static unsigned int frameTimeCount;
static double emuCpuStartMs, rendCpuStartMs;
static int rendClockAtStart;

// Published values (read by the overlay on this same thread)
static float minFrameTime, avgFrameTime, maxFrameTime;
static float emuCpuUsage, emuCpuTime;
static float rendCpuUsage = -1.0f, rendCpuTime;

static double ThreadCpuMs(int clock) {
#ifndef _WIN32
	timespec ts;
	if (clock_gettime((clockid_t)clock, &ts) == 0)
		return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
#endif
	return -1.0;
}

static double EmuCpuMs() {
#ifndef _WIN32
	return ThreadCpuMs((int)CLOCK_THREAD_CPUTIME_ID);
#else
	return -1.0;
#endif
}

static double ElapsedMs(Clock::time_point from, Clock::time_point to) {
	return std::chrono::duration<double, std::milli>(to - from).count();
}

static void ResetBaseline(Clock::time_point now) {
	intervalStart = now;
	hostFrames = vblanks = 0;
	minFrameAcc = avgFrameAcc = maxFrameAcc = 0.0f;
	frameTimeCount = 0;
	emuCpuStartMs = EmuCpuMs();
	// Linux thread clock ids are negative: -1 is the only "no render thread" value.
	rendClockAtStart = g_renderClock.load(std::memory_order_relaxed);
	rendCpuStartMs = rendClockAtStart != -1 ? ThreadCpuMs(rendClockAtStart) : -1.0;
	g_presentCount.store(0, std::memory_order_relaxed);
}

void OnVblank() {
	vblanks++;
}

void OnActualFlip() {
	const Clock::time_point now = Clock::now();
	if (haveLastFlip) {
		const float ms = (float)ElapsedMs(lastFlip, now);
		minFrameAcc = frameTimeCount == 0 ? ms : std::min(minFrameAcc, ms);
		maxFrameAcc = std::max(maxFrameAcc, ms);
		avgFrameAcc += ms;
		frameTimeCount++;
	}
	lastFlip = now;
	haveLastFlip = true;
}

void OnHostFrame() {
	const Clock::time_point now = Clock::now();
	if (!PSP_IsInited()) {
		// Back in the menus: start fresh when the next game runs.
		started = false;
		haveLastFlip = false;
		return;
	}
	if (!started) {
		ResetBaseline(now);
		started = true;
		return;
	}

	hostFrames++;
	const double intervalMs = ElapsedMs(intervalStart, now);
	if (intervalMs < UPDATE_INTERVAL_MS)
		return;

	const double emuNowMs = EmuCpuMs();
	const int rendClock = g_renderClock.load(std::memory_order_relaxed);
	// Emulation thread restarted (CPU time went backwards) or the render thread changed: start a new interval.
	if (emuNowMs < emuCpuStartMs || rendClock != rendClockAtStart) {
		ResetBaseline(now);
		return;
	}

	// Frame times between game frames sent to the screen
	if (frameTimeCount > 0) {
		minFrameTime = minFrameAcc;
		avgFrameTime = avgFrameAcc / (float)frameTimeCount;
		maxFrameTime = maxFrameAcc;
	} else {
		minFrameTime = avgFrameTime = maxFrameTime = 0.0f;
	}

	// Emulation thread CPU usage, time per emulated vblank
	const double emuDeltaMs = emuNowMs - emuCpuStartMs;
	emuCpuUsage = (float)(emuDeltaMs / intervalMs * 100.0);
	emuCpuTime = (float)(emuDeltaMs / std::max(vblanks, 1u));

	// Render thread CPU usage, time per presented frame
	const unsigned int presents = g_presentCount.load(std::memory_order_relaxed);
	const double rendNowMs = rendClock != -1 ? ThreadCpuMs(rendClock) : -1.0;
	if (rendClock != -1 && rendNowMs >= 0.0 && rendCpuStartMs >= 0.0 && rendNowMs >= rendCpuStartMs) {
		const double rendDeltaMs = rendNowMs - rendCpuStartMs;
		rendCpuUsage = (float)(rendDeltaMs / intervalMs * 100.0);
		rendCpuTime = (float)(rendDeltaMs / std::max(presents > 0 ? presents : hostFrames, 1u));
	} else {
		rendCpuUsage = -1.0f;
		rendCpuTime = 0.0f;
	}

	ResetBaseline(now);
}

float GetMinFrameTime() { return minFrameTime; }
float GetAvgFrameTime() { return avgFrameTime; }
float GetMaxFrameTime() { return maxFrameTime; }
float GetEmuCpuUsage() { return emuCpuUsage; }
float GetEmuCpuTime() { return emuCpuTime; }
float GetRendCpuUsage() { return rendCpuUsage; }
float GetRendCpuTime() { return rendCpuTime; }

}  // namespace perf
