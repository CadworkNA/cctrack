/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * What the window shows of a usage window: plain data, filled from the log or from demo data, plus
 * the projection of a rate and the formatting of times and durations in local time.
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cctrack
{
  enum class EState
  {
    NoData,         // nothing read yet
    NoActiveWindow, // the last window has ended and no new one has started
    Active,
    LimitReached
  };

  /** Where usage ends up if it goes on at a constant rate. */
  struct SProjection
  {
    double mRatePerHour{0};             // percent per hour
    std::int64_t mSince{0};             // the start of the stretch the rate was measured over
    double mPercentAtReset{0};          // may exceed 100 when it runs out
    std::optional<std::int64_t> mRunsOutAt; // when it reaches 100 %, if before the reset
  };

  /** One usage window: the 5-hour session or the 7-day week. Times are epoch seconds. */
  struct SWindowView
  {
    EState mState{EState::NoData};
    std::int64_t mLength{0}; // seconds
    std::int64_t mStart{0};
    std::int64_t mReset{0};
    std::int64_t mNow{0};
    double mUsedPercent{0};
    std::vector<std::pair<std::int64_t, double>> mSteps; // (time, percent from then on), ascending
    SProjection mRecent;  // "recent pace"
    SProjection mAverage; // "window average"
    bool mIsRecentHeadline{true}; // which projection drives the run-out marker
    std::int64_t mNewestReading{0};
  };

  struct SView
  {
    SWindowView mSession;
    SWindowView mWeekly;
  };

  enum class EDemo
  {
    Normal,
    Empty, // both windows without data
    Limit, // the session window at its limit
    Ended, // the session window ended
    Weekly // no session window, as on a plan without a 5-hour limit
  };

  inline constexpr std::int64_t SESSION_LENGTH = 5 * 3600;
  inline constexpr std::int64_t WEEK_LENGTH = 7 * 24 * 3600;

  /** Where usage ends up going on at aRatePerHour from aView.mNow, measured since aSince. */
  SProjection project(const SWindowView& aView, double aRatePerHour, std::int64_t aSince);

  /** A believable, deterministic view at a fixed "now". */
  SView makeDemoView(EDemo aDemo);

  /** "08:18". */
  std::string formatClock(std::int64_t aTime);

  /** "Thu 19". */
  std::string formatDay(std::int64_t aTime);

  /** "08:18" for the session window, "Thu 19 08:18" for the weekly one. */
  std::string formatWhen(std::int64_t aTime, bool aWithDay);

  /** "15m", "2h11", "2d 2h". */
  std::string formatDuration(std::int64_t aSeconds);

  /** The first local hour (or local midnight if aIsDaily) after aTime. */
  std::int64_t nextTick(std::int64_t aTime, bool aIsDaily);
}
