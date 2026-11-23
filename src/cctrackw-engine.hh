/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * Usage readings: read from the status line input of Claude Code, kept in monthly CSV files and
 * turned into what the window and the status line show. Times are epoch seconds; nothing here
 * reads the clock.
 */

#pragma once

#include "cctrackw-view.hh"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace cctrackw
{
  /** One reading of one usage window. */
  struct SReading
  {
    std::int64_t mTime{0};
    std::string mSession; // the start of the session id, or "-"
    std::string mWindow;  // "five_hour", "seven_day" or any other name found
    double mUsedPercent{0};
    std::int64_t mResetsAt{0};

    bool operator==(const SReading&) const = default;
  };

  inline constexpr std::size_t MAX_INPUT = 1024 * 1024;         // larger status line input is not parsed
  inline constexpr std::int64_t HISTORY_LENGTH = 8 * 24 * 3600; // of the readings a view is built from

  /** The readings of the status line input of Claude Code, taken at aNow; none for anything malformed. */
  std::vector<SReading> parseStatusLine(std::string_view aText, std::int64_t aNow);

  /** CCTRACKW_DATA_DIR, else %LOCALAPPDATA%\cctrackw, else $XDG_STATE_HOME/cctrackw or ~/.local/state/cctrackw. */
  std::filesystem::path dataDirectory();

  /** The file of the readings of the UTC month of aTime: "readings-2026-11.csv". */
  std::filesystem::path monthFile(const std::filesystem::path& aDirectory, std::int64_t aTime);

  /** Appends the readings that are not repetitions to their month files; false if anything failed. */
  bool appendReadings(const std::filesystem::path& aDirectory, const std::vector<SReading>& aReadings);

  /** The readings taken at aSince or later, in file order; lines that do not parse are skipped. */
  std::vector<SReading> loadReadings(const std::filesystem::path& aDirectory, std::int64_t aSince);

  /** The current window of the readings of window aWindow, aLength seconds long, at aNow. */
  SWindowView buildWindow(const std::vector<SReading>& aReadings, std::string_view aWindow, std::int64_t aLength, std::int64_t aNow);

  /** The session ("five_hour") and weekly ("seven_day") windows at aNow. */
  SView buildView(const std::vector<SReading>& aReadings, std::int64_t aNow);

  /** "5h 45% · out 14:36 · 7d 71% · 87% at reset"; UTF-8, no newline. */
  std::string formatStatusLine(const SView& aView);
}
