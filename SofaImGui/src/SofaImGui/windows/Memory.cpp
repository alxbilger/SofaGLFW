/******************************************************************************
*                 SOFA, Simulation Open-Framework Architecture                *
*                    (c) 2006 INRIA, USTL, UJF, CNRS, MGH                     *
*                                                                             *
* This program is free software; you can redistribute it and/or modify it     *
* under the terms of the GNU General Public License as published by the Free  *
* Software Foundation; either version 2 of the License, or (at your option)   *
* any later version.                                                          *
*                                                                             *
* This program is distributed in the hope that it will be useful, but WITHOUT *
* ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or       *
* FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for    *
* more details.                                                               *
*                                                                             *
* You should have received a copy of the GNU General Public License along     *
* with this program. If not, see <http://www.gnu.org/licenses/>.              *
*******************************************************************************
* Authors: The SOFA Team and external contributors (see Authors.txt)          *
*                                                                             *
* Contact information: contact@sofa-framework.org                             *
******************************************************************************/
#include "Memory.h"

#include <sofa/helper/config.h>
#include <sofa/helper/system/MemoryInfo.h>
#if SOFA_ENABLE_MEMORY_TRACKER
#include <sofa/helper/MemoryTracker.h>
#include <sofa/helper/logging/Messaging.h>
#endif
#include <sofa/type/vector.h>

#include <imgui.h>
#include <implot.h>
#include <IconsFontAwesome6.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#if SOFA_ENABLE_MEMORY_TRACKER
#include <sstream>
#endif

namespace windows
{

namespace
{

using sofa::helper::system::MemoryInfo;
#if SOFA_ENABLE_MEMORY_TRACKER
using sofa::helper::MemoryTracker;
#endif

constexpr double kSamplePeriod = 0.1;     // s, history and OS figures
constexpr double kHeapSamplePeriod = 0.5; // s, the heap figure walks the heap
constexpr std::size_t kHistorySize = 600; // 60 s of history

std::string formatBytes(double bytes)
{
    static constexpr const char* units[] = { "B", "KiB", "MiB", "GiB", "TiB" };
    const bool negative = bytes < 0;
    double value = negative ? -bytes : bytes;
    std::size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < std::size(units))
    {
        value /= 1024.0;
        ++unit;
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), unit == 0 ? "%s%.0f %s" : "%s%.2f %s",
                  negative ? "-" : "", value, units[unit]);
    return buffer;
}

std::string formatBytes(const std::optional<std::size_t>& bytes)
{
    return bytes ? formatBytes(static_cast<double>(*bytes)) : std::string("n/a");
}

float toMiB(const std::optional<std::size_t>& bytes)
{
    return bytes ? static_cast<float>(static_cast<double>(*bytes) / (1024.0 * 1024.0)) : 0.f;
}

/// Fixed-size history of a figure, for the plot.
struct History
{
    sofa::type::vector<float> values;
    void push(float v)
    {
        if (values.size() >= kHistorySize)
            values.erase(values.begin());
        values.push_back(v);
    }
};

struct MemoryWindowState
{
    double lastSample { -1e9 };
    double lastHeapSample { -1e9 };
    MemoryInfo info;
    std::optional<std::size_t> heapBytes;

    History resident;
    History heap;

#if SOFA_ENABLE_MEMORY_TRACKER
    sofa::helper::MemoryTrackerStats stats;
    sofa::helper::MemoryTrackerStats previousStats;
    double allocationsPerSecond { 0 };

    History tracked;

    // leak tracking
    int callStackDepth { 16 };
    std::uint64_t checkpoint { 0 };
    std::size_t leakCount { 0 };
    std::size_t leakBytes { 0 };
    std::string report;
#endif
};

void sample(MemoryWindowState& s, double now)
{
    if (now - s.lastHeapSample >= kHeapSamplePeriod)
    {
        s.heapBytes = MemoryInfo::getHeapAllocatedBytes();
        s.lastHeapSample = now;
    }

    s.info = MemoryInfo::query(false);
    s.resident.push(toMiB(s.info.residentBytes));
    s.heap.push(toMiB(s.heapBytes));

#if SOFA_ENABLE_MEMORY_TRACKER
    const double elapsed = now - s.lastSample;
    s.previousStats = s.stats;
    s.stats = MemoryTracker::getStats();
    if (elapsed > 0 && elapsed < 10 * kSamplePeriod)
    {
        s.allocationsPerSecond =
            static_cast<double>(s.stats.totalAllocations - s.previousStats.totalAllocations) / elapsed;
    }
    s.tracked.push(static_cast<float>(static_cast<double>(s.stats.liveBytes) / (1024.0 * 1024.0)));

    // Leaks since the checkpoint, refreshed at the sampling period only:
    // it copies all the records
    if (MemoryTracker::isLeakTrackingEnabled())
    {
        const auto allocations = MemoryTracker::getLiveAllocations(s.checkpoint);
        s.leakCount = allocations.size();
        s.leakBytes = 0;
        for (const auto& a : allocations)
            s.leakBytes += a.size;
    }
#endif

    s.lastSample = now;
}

void row(const char* label, const std::string& value, const char* tooltip)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(label);
    if (tooltip && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tooltip);
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(value.c_str());
}

void showProcessSection(const MemoryWindowState& s)
{
    if (!ImGui::CollapsingHeader("Process", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    if (ImGui::BeginTable("##MemoryProcess", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        row("Resident", formatBytes(s.info.residentBytes),
            "Physical memory currently used by the process (working set / RSS)");
        row("Peak resident", formatBytes(s.info.peakResidentBytes),
            "Largest resident memory since the process started");
        row("Private", formatBytes(s.info.privateBytes),
            "Memory committed for this process only (private bytes / anonymous + swap)");
        row("Heap allocated", formatBytes(s.heapBytes),
            "Bytes handed out by malloc / operator new in all the modules and not freed yet");
        ImGui::EndTable();
    }
}

#if SOFA_ENABLE_MEMORY_TRACKER
void showTrackerSection(MemoryWindowState& s)
{
    if (!ImGui::CollapsingHeader("Tracked allocations", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    if (ImGui::BeginTable("##MemoryTracker", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        row("Live", formatBytes(static_cast<double>(s.stats.liveBytes)),
            "Bytes allocated through operator new and not freed yet");
        row("Live blocks", std::to_string(s.stats.liveAllocations), nullptr);
        row("Peak", formatBytes(static_cast<double>(s.stats.peakLiveBytes)),
            "Largest live size since start or last reset");
        row("Allocations", std::to_string(s.stats.totalAllocations), nullptr);
        row("Deallocations", std::to_string(s.stats.totalDeallocations), nullptr);
        row("Allocated in total", formatBytes(static_cast<double>(s.stats.totalAllocatedBytes)), nullptr);
        char rate[32];
        std::snprintf(rate, sizeof(rate), "%.0f /s", s.allocationsPerSecond);
        row("Allocation rate", rate, nullptr);
        ImGui::EndTable();
    }
    if (ImGui::Button(ICON_FA_ROTATE_LEFT "  Reset peak"))
        MemoryTracker::resetPeak();
}
#endif

void showHistorySection(const MemoryWindowState& s)
{
    if (!ImGui::CollapsingHeader("History", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    if (ImPlot::BeginPlot("##MemoryHistory", ImVec2(-1, 200)))
    {
        ImPlot::SetupAxes("Samples", "MiB", ImPlotAxisFlags_AutoFit, ImPlotAxisFlags_AutoFit);
        ImPlot::PlotLine("Resident", s.resident.values.data(), static_cast<int>(s.resident.values.size()));
        if (s.heapBytes)
            ImPlot::PlotLine("Heap", s.heap.values.data(), static_cast<int>(s.heap.values.size()));
#if SOFA_ENABLE_MEMORY_TRACKER
        ImPlot::PlotLine("Tracked", s.tracked.values.data(), static_cast<int>(s.tracked.values.size()));
#endif
        ImPlot::EndPlot();
    }
}

#if SOFA_ENABLE_MEMORY_TRACKER
void showLeakSection(MemoryWindowState& s)
{
    if (!ImGui::CollapsingHeader("Leak tracking"))
        return;

    ImGui::TextWrapped("Records every allocation with its call stack until it is freed. "
                       "Slows down the allocations a lot: enable it only to look for leaks.");

    bool enabled = MemoryTracker::isLeakTrackingEnabled();
    ImGui::SetNextItemWidth(120);
    ImGui::SliderInt("Call stack depth", &s.callStackDepth, 0, 32);
    if (ImGui::Checkbox("Enabled", &enabled))
    {
        MemoryTracker::setLeakTrackingEnabled(enabled, static_cast<unsigned int>(s.callStackDepth));
        s.checkpoint = MemoryTracker::checkpoint();
        s.report.clear();
    }
    if (!enabled)
        return;

    if (ImGui::Button(ICON_FA_FLAG "  Checkpoint"))
    {
        s.checkpoint = MemoryTracker::checkpoint();
        s.report.clear();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Only consider what is allocated from now on");

    ImGui::SameLine();
    ImGui::Text("%zu block(s), %s still allocated since the checkpoint",
                s.leakCount, formatBytes(static_cast<double>(s.leakBytes)).c_str());

    if (ImGui::Button(ICON_FA_MAGNIFYING_GLASS "  Report"))
    {
        std::ostringstream out;
        MemoryTracker::reportLeaks(out, s.checkpoint, 20);
        s.report = out.str();
        msg_info("Memory") << s.report;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Group the blocks by call stack, show them here and in the log");

    if (!s.report.empty())
    {
        ImGui::BeginChild("##LeakReport", ImVec2(0, 250), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::TextUnformatted(s.report.c_str());
        ImGui::EndChild();
    }
}
#endif

} // namespace

void showMemory(const char* const& windowNameMemory, WindowState& winManagerMemory)
{
    if (!*winManagerMemory.getStatePtr())
        return;

    static MemoryWindowState state;

    const double now = ImGui::GetTime();
    if (now - state.lastSample >= kSamplePeriod)
        sample(state, now);

    if (ImGui::Begin(windowNameMemory, winManagerMemory.getStatePtr()))
    {
        showProcessSection(state);
#if SOFA_ENABLE_MEMORY_TRACKER
        showTrackerSection(state);
#endif
        showHistorySection(state);
#if SOFA_ENABLE_MEMORY_TRACKER
        showLeakSection(state);
#else
        ImGui::Spacing();
        ImGui::TextDisabled(ICON_FA_CIRCLE_INFO
            "  Configure SOFA with SOFA_ENABLE_MEMORY_TRACKER=ON to count the "
            "allocations of each module and look for memory leaks.");
#endif
    }
    ImGui::End();
}

} // namespace windows
