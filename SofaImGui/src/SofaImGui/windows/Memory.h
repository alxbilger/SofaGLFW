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
#pragma once

#include <SofaImGui/config.h>
#include "WindowState.h"

namespace windows
{

/**
 * @brief Shows the Memory window.
 *
 * Displays in real time the memory of the process as reported by the
 * operating system (sofa::helper::system::MemoryInfo) and a history plot.
 * When SOFA is built with SOFA_ENABLE_MEMORY_TRACKER, it also shows the
 * allocations counted by sofa::helper::MemoryTracker and controls to look for
 * memory leaks.
 *
 * @param windowNameMemory The name of the Memory window.
 * @param winManagerMemory The persistent open/closed state of the window.
 */
void showMemory(const char* const& windowNameMemory, WindowState& winManagerMemory);

} // namespace windows
