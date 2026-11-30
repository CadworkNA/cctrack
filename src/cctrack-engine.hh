/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * Usage readings: read from the status line input of Claude Code, kept in an SQLite database and
 * turned into what the window and the status line show. Times are epoch seconds; nothing here
 * reads the clock.
 */

#pragma once

#include "cctrack-view.hh"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;

namespace cctrack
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

  inline constexpr std::size_t MAX_STATUS_INPUT = 1024 * 1024;  // larger status line input is not parsed
  inline constexpr std::int64_t HISTORY_LENGTH = 8 * 24 * 3600; // of the readings a view is built from

  /** The readings of the status line input of Claude Code, taken at aNow; none for anything malformed. */
  std::vector<SReading> parseStatusLine(std::string_view aText, std::int64_t aNow);

  /** The environment variable aName (ASCII), empty if not set. */
  std::filesystem::path environment(std::string_view aName);

  /** The full path of the running program; aArgument is its argv[0], used where the system cannot tell. */
  std::filesystem::path programPath(const char* aArgument);

  /** CCTRACK_DATA_DIR, else %LOCALAPPDATA%\cctrack, ~/Library/Application Support/cctrack on macOS, else
   * $XDG_STATE_HOME/cctrack or ~/.local/state/cctrack. */
  std::filesystem::path dataDirectory();

  /** The database "cctrack.db" of a directory, opened when first needed and kept open. Creating it
   * imports the "readings-*.csv" files of version 0.1.0 and then deletes them. Its functions do not throw. */
  class CReadingLog
  {
  public:
    explicit CReadingLog(std::filesystem::path aDirectory);
    ~CReadingLog();
    CReadingLog(const CReadingLog&) = delete;
    CReadingLog& operator=(const CReadingLog&) = delete;

    /** Adds the readings that are not repetitions and deletes those of more than 90 days before the
     * newest added; creates the directory and the database if missing; false if anything failed. */
    bool append(const std::vector<SReading>& aReadings);

    /** The readings taken at aSince or later, by time; none without a database or if anything failed. */
    std::vector<SReading> load(std::int64_t aSince);

    /** Whether another connection changed the database since the last call; true at the first call
     * that finds the database. */
    bool hasChanged();

  private:
    bool open(bool aMayCreate);

    std::filesystem::path mDirectory;
    sqlite3* mDatabase{nullptr};
    std::int64_t mDataVersion{-1}; // as last read, -1 for none
  };

  /** CReadingLog::append on a log of its own. */
  bool appendReadings(const std::filesystem::path& aDirectory, const std::vector<SReading>& aReadings);

  /** CReadingLog::load on a log of its own. */
  std::vector<SReading> loadReadings(const std::filesystem::path& aDirectory, std::int64_t aSince);

  /** The current window of the readings of window aWindow, aLength seconds long, at aNow. */
  SWindowView buildWindow(const std::vector<SReading>& aReadings, std::string_view aWindow, std::int64_t aLength, std::int64_t aNow);

  /** The session ("five_hour") and weekly ("seven_day") windows at aNow; no session window once the weekly readings
   * go on without session ones, as after a change to a plan without a 5-hour limit. */
  SView buildView(const std::vector<SReading>& aReadings, std::int64_t aNow);

  /** "5h 45% · out 14:36 · 7d 71% · 87% at reset"; UTF-8, no newline. */
  std::string formatStatusLine(const SView& aView);
}
