#pragma once

// Platform services for VoxChordReplay's CPU measurement
// (directions/2026-11-28-cpu-measurement.md). Kept out of ReplayHarnessMain.cpp
// so <windows.h> never meets the JUCE headers.

#include <chrono>
#include <string>

namespace replay
{
struct PowerInfo
{
    std::string source = "unknown"; // "AC", "battery", "unknown"
    std::string plan = "unknown";   // active power scheme friendly name, or "unknown"
};

PowerInfo queryPowerInfo();

bool isRealtimePacingSupported() noexcept;

// Raises the calling thread to audio priority (TIME_CRITICAL + MMCSS "Pro Audio")
// and prepares a high-resolution timer. Returns false if pacing is unsupported.
// description receives what was actually enabled, for the machine record.
bool beginRealtimePacing (std::string& description);

// Waits without spinning until deadline; returns at once if it has passed.
void sleepUntil (std::chrono::steady_clock::time_point deadline);

void endRealtimePacing();
} // namespace replay
