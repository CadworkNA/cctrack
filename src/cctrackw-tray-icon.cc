/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The image of the tray icon: plain pixels, without Windows, ImGui or GLFW, so that the tests can
 * check it.
 */

#include "cctrackw-tray.hh"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cctrackw
{
  namespace
  {
    constexpr int SUBSAMPLES = 4;                // per side of a pixel
    constexpr double RING_WIDTH = 0.3;           // of the outer radius
    constexpr double OUTER_RADIUS = 15.0 / 16.0; // of half the size, room for the soft edge

    /** A colour, sRGB, and its opacity from 0 to 1. */
    struct SInk
    {
      double mRed, mGreen, mBlue, mAlpha;
    };
  }

  STrayIcon trayIconOf(const SView& aView)
  {
    const SWindowView& lSession = aView.mSession;
    if (lSession.mState != EState::Active && lSession.mState != EState::LimitReached)
    {
      return {0, ETrayState::NoData};
    }
    const SProjection& lHeadline = lSession.mIsRecentHeadline ? lSession.mRecent : lSession.mAverage;
    const bool lIsAlert = lSession.mState == EState::LimitReached || lHeadline.mRunsOutAt.has_value();
    return {static_cast<int>(std::lround(std::clamp(lSession.mUsedPercent, 0.0, 100.0))), lIsAlert ? ETrayState::Alert : ETrayState::Normal};
  }

  std::vector<std::uint8_t> drawTrayIcon(const int aSize, const STrayIcon& aIcon)
  {
    const SInk lTrack{128, 128, 128, 0.5};
    const SInk lArc = aIcon.mState == ETrayState::Alert ? SInk{220, 60, 60, 1} : SInk{230, 180, 40, 1};
    const double lShare = aIcon.mState == ETrayState::NoData ? 0 : std::clamp(aIcon.mPercent, 0, 100) / 100.0;
    const double lCentre = aSize / 2.0;
    const double lOuter = lCentre * OUTER_RADIUS;
    const double lInner = lOuter * (1 - RING_WIDTH);
    std::vector<std::uint8_t> lPixels(static_cast<std::size_t>(aSize) * static_cast<std::size_t>(aSize) * 4);
    for (int lY = 0; lY < aSize; ++lY)
    {
      for (int lX = 0; lX < aSize; ++lX)
      {
        // The sum of the inks of the subsamples, premultiplied.
        SInk lSum{0, 0, 0, 0};
        for (int lSample = 0; lSample < SUBSAMPLES * SUBSAMPLES; ++lSample)
        {
          const double lDx = lX + (lSample % SUBSAMPLES + 0.5) / SUBSAMPLES - lCentre;
          const double lDy = lY + (lSample / SUBSAMPLES + 0.5) / SUBSAMPLES - lCentre;
          const double lRadius = std::hypot(lDx, lDy);
          if (lRadius < lInner || lRadius > lOuter)
          {
            continue;
          }
          double lTurn = std::atan2(lDx, -lDy) / (2 * std::numbers::pi); // clockwise from 12 o'clock
          lTurn += lTurn < 0 ? 1 : 0;
          const SInk& lInk = lTurn < lShare ? lArc : lTrack;
          lSum = {lSum.mRed + lInk.mRed * lInk.mAlpha, lSum.mGreen + lInk.mGreen * lInk.mAlpha, lSum.mBlue + lInk.mBlue * lInk.mAlpha,
                  lSum.mAlpha + lInk.mAlpha};
        }
        if (lSum.mAlpha > 0)
        {
          std::uint8_t* lPixel = &lPixels[(static_cast<std::size_t>(lY) * static_cast<std::size_t>(aSize) + static_cast<std::size_t>(lX)) * 4];
          lPixel[0] = static_cast<std::uint8_t>(std::lround(lSum.mRed / lSum.mAlpha));
          lPixel[1] = static_cast<std::uint8_t>(std::lround(lSum.mGreen / lSum.mAlpha));
          lPixel[2] = static_cast<std::uint8_t>(std::lround(lSum.mBlue / lSum.mAlpha));
          lPixel[3] = static_cast<std::uint8_t>(std::lround(255 * lSum.mAlpha / (SUBSAMPLES * SUBSAMPLES)));
        }
      }
    }
    return lPixels;
  }
}
