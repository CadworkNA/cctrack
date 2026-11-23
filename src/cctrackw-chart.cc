/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The chart of a usage window. Lines along the axes and the usage are rectangles of whole pixels,
 * crisp and without seams; sloped lines are anti-aliased and left exactly where they fall.
 */

#include "cctrackw-chart.hh"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <vector>

namespace cctrackw
{
  namespace
  {
    constexpr float FONT_SIZE = 13.0F;    // of the axis labels, markers and legend
    constexpr double MERGE_PERCENT = 1.0; // projections ending closer than this are drawn as one

    /** Maps time and percent to pixels. */
    struct SPlot
    {
      ImVec2 mMin;
      ImVec2 mMax;
      std::int64_t mStart{0};
      std::int64_t mReset{0};

      float x(const std::int64_t aTime) const
      {
        return mMin.x + (mMax.x - mMin.x) * static_cast<float>(static_cast<double>(aTime - mStart) / static_cast<double>(mReset - mStart));
      }

      float y(const double aPercent) const
      {
        return mMax.y - (mMax.y - mMin.y) * static_cast<float>(aPercent / 100);
      }

      std::int64_t timeAt(const float aX) const
      {
        return mStart + static_cast<std::int64_t>(static_cast<double>(mReset - mStart) * (aX - mMin.x) / (mMax.x - mMin.x));
      }
    };

    /** A horizontal line aThickness whole pixels high, its top row at aY. */
    void hLine(ImDrawList& aDrawList, const float aLeft, const float aRight, const float aY, const ImU32 aColour, const float aThickness)
    {
      aDrawList.AddRectFilled({std::round(aLeft), std::floor(aY)}, {std::round(aRight), std::floor(aY) + aThickness}, aColour);
    }

    /** A vertical line aThickness whole pixels wide, its left column at aX. */
    void vLine(ImDrawList& aDrawList, const float aX, const float aTop, const float aBottom, const ImU32 aColour, const float aThickness)
    {
      aDrawList.AddRectFilled({std::floor(aX), std::round(aTop)}, {std::floor(aX) + aThickness, std::round(aBottom)}, aColour);
    }

    float textWidth(const std::string& aText, const float aSize)
    {
      return ImGui::GetFont()->CalcTextSizeA(aSize, FLT_MAX, 0, aText.c_str()).x;
    }

    void text(ImDrawList& aDrawList, const float aX, const float aY, const ImU32 aColour, const std::string& aText, const float aSize)
    {
      aDrawList.AddText(ImGui::GetFont(), aSize, ImVec2{std::round(aX), std::round(aY)}, aColour, aText.c_str());
    }

    /** Where a projection's line ends: at 100 % when it runs out, else at the reset. */
    std::pair<std::int64_t, double> getEnd(const SWindowView& aView, const SProjection& aProjection)
    {
      if (aProjection.mRunsOutAt && *aProjection.mRunsOutAt < aView.mReset)
      {
        return {*aProjection.mRunsOutAt, 100.0};
      }
      return {aView.mReset, std::min(aProjection.mPercentAtReset, 100.0)};
    }

    /** The projected percent at a time after now, along the drawn line. */
    double getProjected(const SWindowView& aView, const SProjection& aProjection, const std::int64_t aTime)
    {
      const auto [lEnd, lPercent] = getEnd(aView, aProjection);
      if (aTime >= lEnd || lEnd <= aView.mNow)
      {
        return lPercent;
      }
      return aView.mUsedPercent + (lPercent - aView.mUsedPercent) * static_cast<double>(aTime - aView.mNow) / static_cast<double>(lEnd - aView.mNow);
    }

    double getUsageAt(const SWindowView& aView, const std::int64_t aTime)
    {
      double lPercent = 0;
      for (const auto& [lTime, lValue] : aView.mSteps)
      {
        if (lTime > aTime)
        {
          break;
        }
        lPercent = lValue;
      }
      return lPercent;
    }

    struct SSeries
    {
      const char* mName;
      ImU32 mColour;
      bool mIsDashed;
      const SProjection* mProjection; // null for usage and budget
    };
  }

  void dashedLine(ImDrawList& aDrawList, const ImVec2 aFrom, const ImVec2 aTo, const ImU32 aColour, const float aThickness, const float aDash, const float aGap)
  {
    const float lLength = std::hypot(aTo.x - aFrom.x, aTo.y - aFrom.y);
    const auto lPoint = [&](const float aDistance) {
      const float lShare = std::min(aDistance, lLength) / lLength;
      return ImVec2{aFrom.x + (aTo.x - aFrom.x) * lShare, aFrom.y + (aTo.y - aFrom.y) * lShare};
    };
    for (int lDash = 0; static_cast<float>(lDash) * (aDash + aGap) < lLength; ++lDash)
    {
      const float lStart = static_cast<float>(lDash) * (aDash + aGap);
      aDrawList.AddLine(lPoint(lStart), lPoint(lStart + aDash), aColour, aThickness);
    }
  }

  void drawChart(ImDrawList& aDrawList, const SWindowView& aView, const ImVec2 aMin, const ImVec2 aMax, const float aScale, const SColours& aColours)
  {
    const float lFont = FONT_SIZE * aScale;
    const float lThin = std::max(1.0F, std::round(aScale));
    const float lBold = std::max(2.0F, std::round(2 * aScale)); // the usage line
    const float lLabelRow = std::round(lFont + 7 * aScale);
    const float lAxisRow = std::round(lFont + 8 * aScale);
    const float lLegendRow = std::round(lFont + 12 * aScale);
    const bool lHasLegend = aMax.y - aMin.y - lLabelRow - lAxisRow - lLegendRow >= 80 * aScale;
    const float lLegendTop = std::round(aMax.y - lFont);
    SPlot lPlot{{std::round(aMin.x + textWidth("100%", lFont) + 10 * aScale), std::round(aMin.y + lLabelRow)},
                {std::round(aMax.x - 2 * aScale), std::round(aMax.y - lAxisRow - (lHasLegend ? lLegendRow : 0))},
                aView.mStart,
                aView.mReset};
    if (lPlot.mMax.y - lPlot.mMin.y < 24 * aScale || aView.mReset <= aView.mStart)
    {
      return;
    }
    const bool lIsDaily = aView.mLength > 24 * 3600;

    // Grid and axis labels; on a low plot only every second or fourth label.
    const float lQuarter = (lPlot.mMax.y - lPlot.mMin.y) / 4;
    const int lLabelStep = lQuarter >= 1.3F * lFont ? 25 : 2 * lQuarter >= 1.3F * lFont ? 50 : 100;
    for (int lPercent = 0; lPercent <= 100; lPercent += 25)
    {
      const float lY = lPlot.y(lPercent);
      hLine(aDrawList, lPlot.mMin.x, lPlot.mMax.x, lY, lPercent == 0 ? aColours.mBaseline : aColours.mGrid, lThin);
      const std::string lLabel = std::to_string(lPercent) + "%";
      if (lPercent % lLabelStep == 0)
      {
        text(aDrawList, lPlot.mMin.x - 8 * aScale - textWidth(lLabel, lFont), lY - lFont / 2, aColours.mDimText, lLabel, lFont);
      }
    }
    float lLastLabelRight = -FLT_MAX;
    for (std::int64_t lTick = nextTick(aView.mStart - 1, lIsDaily); lTick <= aView.mReset; lTick = nextTick(lTick, lIsDaily))
    {
      const float lX = lPlot.x(lTick);
      vLine(aDrawList, lX, lPlot.mMin.y, lPlot.mMax.y, aColours.mGrid, lThin);
      vLine(aDrawList, lX, lPlot.mMax.y, lPlot.mMax.y + 4 * aScale, aColours.mBaseline, lThin);
      const std::string lLabel = lIsDaily ? formatDay(lTick) : formatClock(lTick);
      const float lWidth = textWidth(lLabel, lFont);
      const float lLeft = lX - lWidth / 2;
      if (lLeft >= aMin.x && lLeft + lWidth <= aMax.x && lLeft >= lLastLabelRight + 8 * aScale)
      {
        text(aDrawList, lLeft, lPlot.mMax.y + 6 * aScale, aColours.mDimText, lLabel, lFont);
        lLastLabelRight = lLeft + lWidth;
      }
    }

    // Budget pace behind everything else.
    std::vector<SSeries> lLegend;
    dashedLine(aDrawList, {lPlot.mMin.x, lPlot.y(0)}, {lPlot.mMax.x, lPlot.y(100)}, aColours.mBudget, lThin, 4 * aScale, 4 * aScale);

    // Usage: a rectangle per step on whole pixels, so that neighbours meet without a seam, filled
    // with a gradient that fades towards the baseline; its outline on top.
    const auto lFillAt = [&](const float aY) {
      const float lShare = 0.12F + 0.88F * (lPlot.mMax.y - aY) / (lPlot.mMax.y - lPlot.mMin.y);
      const auto lAlpha = static_cast<ImU32>(static_cast<float>(aColours.mUsageFill >> IM_COL32_A_SHIFT) * lShare);
      return (aColours.mUsageFill & ~IM_COL32_A_MASK) | (lAlpha << IM_COL32_A_SHIFT);
    };
    float lLastY = -1; // the top of the step before, for the vertical edge to it
    for (std::size_t lStep = 0; lStep < aView.mSteps.size(); ++lStep)
    {
      const std::int64_t lFrom = std::max(aView.mSteps[lStep].first, aView.mStart);
      const std::int64_t lTo = std::min(lStep + 1 < aView.mSteps.size() ? aView.mSteps[lStep + 1].first : aView.mNow, aView.mNow);
      if (lTo <= lFrom)
      {
        continue;
      }
      const float lLeft = std::round(lPlot.x(lFrom));
      const float lRight = std::round(lPlot.x(lTo));
      const float lY = std::round(lPlot.y(aView.mSteps[lStep].second));
      aDrawList.AddRectFilledMultiColor({lLeft, lY}, {lRight, lPlot.mMax.y}, lFillAt(lY), lFillAt(lY), lFillAt(lPlot.mMax.y), lFillAt(lPlot.mMax.y));
      hLine(aDrawList, lLeft, lRight + lBold, lY, aColours.mUsage, lBold);
      if (lLastY >= 0)
      {
        vLine(aDrawList, lLeft, std::min(lY, lLastY), std::max(lY, lLastY) + lBold, aColours.mUsage, lBold);
      }
      lLastY = lY;
    }
    if (lLastY >= 0)
    {
      lLegend.push_back({"Usage", aColours.mUsage, false, nullptr});
    }

    // Projections from now on, dashed longer than the budget pace; one line if both end together.
    const SProjection& lHeadline = aView.mIsRecentHeadline ? aView.mRecent : aView.mAverage;
    if (aView.mState == EState::Active)
    {
      const auto lRecentEnd = getEnd(aView, aView.mRecent);
      const auto lAverageEnd = getEnd(aView, aView.mAverage);
      const bool lIsMerged = std::abs(lRecentEnd.second - lAverageEnd.second) < MERGE_PERCENT &&
                             std::abs(lRecentEnd.first - lAverageEnd.first) * 100 < aView.mLength;
      if (!lIsMerged || aView.mIsRecentHeadline)
      {
        lLegend.push_back({"Recent pace", aColours.mRecent, true, &aView.mRecent});
      }
      if (!lIsMerged || !aView.mIsRecentHeadline)
      {
        lLegend.push_back({"Window average", aColours.mAverage, true, &aView.mAverage});
      }
      const ImVec2 lNow{std::round(lPlot.x(aView.mNow)), std::round(lPlot.y(aView.mUsedPercent)) + lBold / 2};
      for (const SSeries& lSeries : lLegend)
      {
        if (lSeries.mProjection != nullptr)
        {
          const auto [lEnd, lPercent] = getEnd(aView, *lSeries.mProjection);
          dashedLine(aDrawList, lNow, {lPlot.x(lEnd), lPlot.y(lPercent)}, lSeries.mColour, 2 * aScale, 9 * aScale, 6 * aScale);
        }
      }
    }
    lLegend.push_back({"Budget pace", aColours.mBudget, true, nullptr});

    // Markers: now, and when the headline projection runs out; labels above the plot, never overlapping.
    const float lLabelY = lPlot.mMin.y - lLabelRow;
    const auto lMarker = [&](const std::int64_t aTime, const ImU32 aColour, const std::string& aLabel) {
      const float lX = lPlot.x(aTime);
      vLine(aDrawList, lX, lPlot.mMin.y - 3 * aScale, lPlot.mMax.y, aColour, lThin);
      const float lWidth = textWidth(aLabel, lFont);
      return std::clamp(std::floor(lX) + lThin / 2 - lWidth / 2, aMin.x, aMax.x - lWidth);
    };
    const std::string lNowLabel = "now " + formatWhen(aView.mNow, lIsDaily);
    float lNowLeft = lMarker(aView.mNow, aColours.mNow, lNowLabel);
    if (aView.mState == EState::Active && lHeadline.mRunsOutAt && *lHeadline.mRunsOutAt < aView.mReset)
    {
      const std::string lOutLabel = "out " + formatWhen(*lHeadline.mRunsOutAt, lIsDaily);
      const float lOutLeft = lMarker(*lHeadline.mRunsOutAt, aColours.mRunOut, lOutLabel);
      text(aDrawList, lOutLeft, lLabelY, aColours.mRunOut, lOutLabel, lFont);
      lNowLeft = std::min(lNowLeft, lOutLeft - 10 * aScale - textWidth(lNowLabel, lFont));
    }
    if (lNowLeft >= aMin.x)
    {
      text(aDrawList, lNowLeft, lLabelY, aColours.mNow, lNowLabel, lFont);
    }

    // Legend of the series drawn.
    float lX = lPlot.mMin.x;
    const float lMid = std::round(lLegendTop + lFont / 2);
    for (const SSeries& lSeries : lLegend)
    {
      if (!lHasLegend)
      {
        break;
      }
      const float lSwatch = 18 * aScale;
      if (lSeries.mProjection != nullptr)
      {
        dashedLine(aDrawList, {lX, lMid}, {lX + lSwatch, lMid}, lSeries.mColour, 2 * aScale, 7 * aScale, 4 * aScale);
      }
      else if (lSeries.mIsDashed)
      {
        dashedLine(aDrawList, {lX, lMid + 0.5F}, {lX + lSwatch, lMid + 0.5F}, lSeries.mColour, lThin, 3 * aScale, 3 * aScale);
      }
      else
      {
        const float lTop = std::round(lMid - 5 * aScale);
        aDrawList.AddRectFilledMultiColor({lX, lTop}, {lX + lSwatch, lMid + 5 * aScale}, aColours.mUsageFill, aColours.mUsageFill, lFillAt(lPlot.mMax.y),
                                          lFillAt(lPlot.mMax.y));
        hLine(aDrawList, lX, lX + lSwatch, lTop, aColours.mUsage, lBold);
      }
      text(aDrawList, lX + lSwatch + 6 * aScale, lLegendTop, aColours.mDimText, lSeries.mName, lFont);
      lX += lSwatch + 6 * aScale + textWidth(lSeries.mName, lFont) + 18 * aScale;
    }

    // Hover: a crosshair, dots on the lines and their values.
    if (!ImGui::IsWindowHovered() || !ImGui::IsMouseHoveringRect(lPlot.mMin, lPlot.mMax))
    {
      return;
    }
    const float lMouseX = ImGui::GetMousePos().x;
    const std::int64_t lTime = lPlot.timeAt(lMouseX);
    vLine(aDrawList, lMouseX, lPlot.mMin.y, lPlot.mMax.y, IM_COL32(255, 255, 255, 50), lThin);
    ImGui::BeginTooltip();
    ImGui::TextUnformatted(formatWhen(lTime, lIsDaily).c_str());
    const auto lValue = [&](const char* aName, const ImU32 aColour, const double aPercent) {
      aDrawList.AddCircleFilled({lMouseX, lPlot.y(aPercent)}, 3.5F * aScale, aColour);
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(aColour), "%s  %.0f %%", aName, aPercent);
    };
    if (lTime <= aView.mNow)
    {
      lValue("usage", aColours.mUsage, getUsageAt(aView, lTime));
    }
    else if (aView.mState == EState::Active)
    {
      lValue("recent pace", aColours.mRecent, getProjected(aView, aView.mRecent, lTime));
      lValue("window average", aColours.mAverage, getProjected(aView, aView.mAverage, lTime));
    }
    ImGui::EndTooltip();
  }
}
