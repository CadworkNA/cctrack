/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The chart of a usage window over its whole length: usage so far, budget pace, projections and
 * markers, drawn with an ImDrawList. Needs the core of Dear ImGui only.
 */

#pragma once

#include "cctrackw-view.hh"

#include <imgui.h>

namespace cctrackw
{
  /** The colours of the window and the chart, sRGB. */
  struct SColours
  {
    ImU32 mBackground{IM_COL32(17, 18, 23, 255)};
    ImU32 mPanel{IM_COL32(23, 24, 31, 255)};
    ImU32 mPanelBorder{IM_COL32(36, 38, 47, 255)};
    ImU32 mText{IM_COL32(215, 215, 220, 255)};
    ImU32 mDimText{IM_COL32(140, 140, 150, 255)};
    ImU32 mGrid{IM_COL32(255, 255, 255, 14)};
    ImU32 mBaseline{IM_COL32(255, 255, 255, 46)};
    ImU32 mUsage{IM_COL32(230, 180, 40, 255)};
    ImU32 mUsageFill{IM_COL32(230, 180, 40, 110)}; // at 100 %, fading towards the baseline
    ImU32 mRecent{IM_COL32(240, 120, 40, 255)};
    ImU32 mAverage{IM_COL32(80, 200, 210, 255)};
    ImU32 mBudget{IM_COL32(140, 140, 140, 150)};
    ImU32 mNow{IM_COL32(70, 140, 240, 255)};
    ImU32 mRunOut{IM_COL32(220, 60, 60, 255)};
    ImU32 mGaugeTrack{IM_COL32(255, 255, 255, 20)};
  };

  /** A dashed straight line from aFrom to aTo; every dash lies exactly on that line. */
  void dashedLine(ImDrawList& aDrawList, ImVec2 aFrom, ImVec2 aTo, ImU32 aColour, float aThickness, float aDash, float aGap);

  /** Draws the chart of aView into the rectangle aMin-aMax; text in the current font. */
  void drawChart(ImDrawList& aDrawList, const SWindowView& aView, ImVec2 aMin, ImVec2 aMax, float aScale, const SColours& aColours);
}
