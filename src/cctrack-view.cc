/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The projection of a rate, the demo view and the formatting of times in local time.
 */

#include "cctrack-view.hh"

#include <array>
#include <cmath>
#include <ctime>
#include <format>

namespace cctrack
{
  namespace
  {
    constexpr std::array<const char*, 7> DAY_NAMES{"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

    std::tm toLocal(const std::int64_t aTime)
    {
      const std::time_t lTime = static_cast<std::time_t>(aTime);
      std::tm lLocal{};
#ifdef _WIN32
      localtime_s(&lLocal, &lTime);
#else
      localtime_r(&lTime, &lLocal);
#endif
      return lLocal;
    }

    std::int64_t fromLocal(std::tm aLocal)
    {
      aLocal.tm_isdst = -1;
      return static_cast<std::int64_t>(std::mktime(&aLocal));
    }

    /** A local time in November 2026, so that the demo reads the same in every time zone. */
    std::int64_t demoTime(const int aDay, const int aHour, const int aMinute)
    {
      std::tm lLocal{};
      lLocal.tm_year = 2026 - 1900;
      lLocal.tm_mon = 10;
      lLocal.tm_mday = aDay;
      lLocal.tm_hour = aHour;
      lLocal.tm_min = aMinute;
      return fromLocal(lLocal);
    }

    /** A stretch of work on one day of the demo: aSteps steps of 1 % from one time to another. */
    struct SBurst
    {
      int mDay, mFromHour, mFromMinute, mToHour, mToMinute, mSteps;
    };

    /** A demo window; the steps of each burst are a little irregular, but always the same. */
    SWindowView makeWindow(const std::int64_t aLength, const std::int64_t aStart, const std::vector<SBurst>& aBursts,
                           const double aRecentRate, const std::int64_t aRecentSpan, const bool aIsRecentHeadline)
    {
      SWindowView lView{EState::Active, aLength, aStart, aStart + aLength, demoTime(19, 8, 18), 0, {{aStart, 0}}, {}, {}, aIsRecentHeadline, 0};
      for (const SBurst& lBurst : aBursts)
      {
        const std::int64_t lFrom = demoTime(lBurst.mDay, lBurst.mFromHour, lBurst.mFromMinute);
        const std::int64_t lLength = demoTime(lBurst.mDay, lBurst.mToHour, lBurst.mToMinute) - lFrom;
        auto lSeed = static_cast<std::uint32_t>(lLength / 60 * 31 + lBurst.mSteps);
        for (int lStep = 0; lStep < lBurst.mSteps; ++lStep)
        {
          lSeed = lSeed * 1664525U + 1013904223U;
          const double lJitter = static_cast<double>(lSeed >> 8) / 16777216.0 - 0.5;
          const double lShare = (lStep + 0.5 + 0.8 * lJitter) / lBurst.mSteps;
          lView.mSteps.emplace_back(lFrom + static_cast<std::int64_t>(static_cast<double>(lLength) * lShare), lView.mSteps.back().second + 1);
        }
      }
      lView.mUsedPercent = lView.mSteps.back().second;
      lView.mRecent = project(lView, aRecentRate, lView.mNow - aRecentSpan);
      lView.mAverage = project(lView, lView.mUsedPercent * 3600 / static_cast<double>(lView.mNow - aStart), aStart);
      lView.mNewestReading = lView.mNow - 60;
      return lView;
    }
  }

  SProjection project(const SWindowView& aView, const double aRatePerHour, const std::int64_t aSince)
  {
    SProjection lProjection{aRatePerHour, aSince, 0, std::nullopt};
    lProjection.mPercentAtReset = aView.mUsedPercent + aRatePerHour * static_cast<double>(aView.mReset - aView.mNow) / 3600;
    const double lRunsOutAt = aRatePerHour > 0 ? static_cast<double>(aView.mNow) + (100 - aView.mUsedPercent) / aRatePerHour * 3600 : HUGE_VAL;
    if (lRunsOutAt < static_cast<double>(aView.mReset))
    {
      lProjection.mRunsOutAt = static_cast<std::int64_t>(lRunsOutAt);
    }
    return lProjection;
  }

  SView makeDemoView(const EDemo aDemo)
  {
    SView lView;
    lView.mSession.mLength = SESSION_LENGTH;
    lView.mWeekly.mLength = WEEK_LENGTH;
    if (aDemo != EDemo::Empty)
    {
      // A session with a quiet stretch and a faster end, at its limit 40 minutes before the reset, or
      // ended at 06:40; a week with flat nights and busy days.
      if (aDemo == EDemo::Limit)
      {
        lView.mSession = makeWindow(SESSION_LENGTH, demoTime(19, 3, 58), {{19, 4, 0, 5, 30, 35}, {19, 6, 10, 7, 0, 25}, {19, 7, 20, 8, 5, 40}},
                                    0, 30 * 60, true);
        lView.mSession.mState = EState::LimitReached;
      }
      else if (aDemo == EDemo::Ended)
      {
        lView.mSession = makeWindow(SESSION_LENGTH, demoTime(19, 1, 40), {{19, 1, 45, 3, 30, 30}, {19, 4, 0, 6, 20, 34}}, 0, 30 * 60, true);
        lView.mSession.mState = EState::NoActiveWindow;
      }
      else
      {
        lView.mSession = makeWindow(SESSION_LENGTH, demoTime(19, 5, 30), {{19, 5, 34, 6, 50, 22}, {19, 7, 5, 7, 15, 1}, {19, 7, 30, 8, 17, 21}},
                                    28.8, 30 * 60, true);
      }
      lView.mWeekly = makeWindow(WEEK_LENGTH, demoTime(14, 10, 0),
                                 {{14, 11, 0, 16, 30, 4}, {15, 14, 0, 17, 0, 2}, {16, 8, 30, 12, 0, 8}, {16, 13, 0, 18, 30, 9},
                                  {17, 8, 15, 12, 15, 9}, {17, 13, 0, 19, 0, 10}, {18, 8, 40, 12, 0, 8}, {18, 13, 15, 18, 45, 9},
                                  {18, 20, 30, 22, 0, 1}, {19, 8, 0, 8, 17, 3}},
                                 0.55, 2 * 24 * 3600, false);
    }
    if (aDemo == EDemo::Weekly)
    {
      lView.mSession = SWindowView{};
      lView.mSession.mLength = SESSION_LENGTH;
      lView.mSession.mNow = lView.mWeekly.mNow;
    }
    return lView;
  }

  std::string formatClock(const std::int64_t aTime)
  {
    const std::tm lLocal = toLocal(aTime);
    return std::format("{:02}:{:02}", lLocal.tm_hour, lLocal.tm_min);
  }

  std::string formatDay(const std::int64_t aTime)
  {
    const std::tm lLocal = toLocal(aTime);
    return std::format("{} {}", DAY_NAMES[static_cast<std::size_t>(lLocal.tm_wday)], lLocal.tm_mday);
  }

  std::string formatWhen(const std::int64_t aTime, const bool aWithDay)
  {
    return aWithDay ? formatDay(aTime) + " " + formatClock(aTime) : formatClock(aTime);
  }

  std::string formatDuration(const std::int64_t aSeconds)
  {
    const std::int64_t lMinutes = aSeconds / 60;
    if (lMinutes < 60)
    {
      return std::format("{}m", lMinutes);
    }
    if (lMinutes < 24 * 60)
    {
      return std::format("{}h{:02}", lMinutes / 60, lMinutes % 60);
    }
    const std::int64_t lHours = lMinutes / 60 % 24;
    return lHours == 0 ? std::format("{}d", lMinutes / (24 * 60)) : std::format("{}d {}h", lMinutes / (24 * 60), lHours);
  }

  std::int64_t nextTick(const std::int64_t aTime, const bool aIsDaily)
  {
    // mktime() normalises the overflowing fields, across daylight saving changes too.
    std::tm lLocal = toLocal(aTime);
    lLocal.tm_min = 0;
    lLocal.tm_sec = 0;
    if (aIsDaily)
    {
      lLocal.tm_hour = 0;
    }
    std::int64_t lTick = fromLocal(lLocal);
    while (lTick <= aTime)
    {
      ++(aIsDaily ? lLocal.tm_mday : lLocal.tm_hour);
      lTick = fromLocal(lLocal);
    }
    return lTick;
  }
}
