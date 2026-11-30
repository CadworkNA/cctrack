/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The status line parser, the readings database, the usage windows and the status line text.
 */

#include "cctrack-engine.hh"

#include <nlohmann/json.hpp>
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

namespace cctrack
{
  namespace
  {
    constexpr std::int64_t DAY = 24 * 3600;
    constexpr std::int64_t REPEAT_PERIOD = 5 * 60;   // an unchanged reading is stored again after this
    constexpr std::int64_t KEPT_PERIOD = 90 * DAY;   // older readings are deleted
    constexpr int BUSY_TIMEOUT = 2000;               // milliseconds to wait for another process
    constexpr std::int64_t RESET_TOLERANCE = 300;    // reset times this close are the same window
    constexpr double DROP = 5;                       // a session reporting this much less is a real drop

    constexpr const char* SCHEMA = R"(
      CREATE TABLE readings (
        time      INTEGER NOT NULL,
        session   TEXT    NOT NULL,
        window    TEXT    NOT NULL,
        used      REAL    NOT NULL,
        resets_at INTEGER NOT NULL
      ) STRICT;
      CREATE INDEX readings_by_time ON readings (time);
      CREATE INDEX readings_by_session ON readings (session, window, time);)";
    constexpr const char* INSERT_READING = "INSERT INTO readings (time, session, window, used, resets_at) VALUES (?1, ?2, ?3, ?4, ?5)";

    bool isSessionChar(const char aChar)
    {
      return (aChar >= 'A' && aChar <= 'Z') || (aChar >= 'a' && aChar <= 'z') || (aChar >= '0' && aChar <= '9') || aChar == '-';
    }

    bool isWindowChar(const char aChar)
    {
      return (aChar >= 'a' && aChar <= 'z') || (aChar >= '0' && aChar <= '9') || aChar == '_';
    }

    bool isName(const std::string_view aText, const std::size_t aMaxLength, bool (*aIsAllowed)(char))
    {
      return !aText.empty() && aText.size() <= aMaxLength && std::all_of(aText.begin(), aText.end(), aIsAllowed);
    }

    /** A number that is the whole of aText. */
    bool parseNumber(const std::string_view aText, std::int64_t& aValue)
    {
      const auto [lEnd, lError] = std::from_chars(aText.data(), aText.data() + aText.size(), aValue);
      return lError == std::errc{} && lEnd == aText.data() + aText.size();
    }

    /** A decimal number that is the whole of aText, without a "+" sign. With strtod: libc++ has from_chars of a double
     * only from macOS 26. cctrack never changes the C locale, so the decimal point is ".". */
    bool parseNumber(const std::string_view aText, double& aValue)
    {
      if (aText.empty() || aText.find_first_not_of("-.0123456789eE") != std::string_view::npos)
      {
        return false;
      }
      const std::string lText{aText};
      char* lEnd = nullptr;
      errno = 0;
      aValue = std::strtod(lText.c_str(), &lEnd);
      return errno == 0 && lEnd == lText.c_str() + lText.size();
    }

    bool isPercent(const double aValue)
    {
      return std::isfinite(aValue) && aValue >= 0 && aValue <= 1000;
    }

    /** A finite, non-negative number of a JSON object. */
    std::optional<double> getNumber(const nlohmann::json& aObject, const char* aKey)
    {
      if (!aObject.is_object())
      {
        return std::nullopt;
      }
      const auto lValue = aObject.find(aKey);
      if (lValue == aObject.end() || !lValue->is_number())
      {
        return std::nullopt;
      }
      const double lNumber = lValue->get<double>();
      return std::isfinite(lNumber) && lNumber >= 0 ? std::optional{lNumber} : std::nullopt;
    }

    /** The "readings-YYYY-MM.csv" files of version 0.1.0, oldest first. */
    std::vector<std::filesystem::path> listCsvFiles(const std::filesystem::path& aDirectory)
    {
      std::vector<std::filesystem::path> lFiles;
      std::error_code lError;
      for (std::filesystem::directory_iterator lEntry{aDirectory, lError}, lEnd; !lError && lEntry != lEnd; lEntry.increment(lError))
      {
        const std::u8string lName = lEntry->path().filename().u8string();
        if (lName.starts_with(u8"readings-") && lName.ends_with(u8".csv"))
        {
          lFiles.push_back(lEntry->path());
        }
      }
      std::sort(lFiles.begin(), lFiles.end());
      return lFiles;
    }

    /** "time,session,window,used,resets_at". */
    std::optional<SReading> parseLine(const std::string_view aLine)
    {
      std::array<std::string_view, 5> lFields;
      std::size_t lStart = 0;
      for (std::size_t lField = 0; lField < lFields.size(); ++lField)
      {
        const std::size_t lComma = lField + 1 < lFields.size() ? aLine.find(',', lStart) : aLine.size();
        if (lComma == std::string_view::npos)
        {
          return std::nullopt;
        }
        lFields[lField] = aLine.substr(lStart, lComma - lStart);
        lStart = lComma + 1;
      }
      SReading lReading{0, std::string{lFields[1]}, std::string{lFields[2]}, 0, 0};
      const bool lIsValid = parseNumber(lFields[0], lReading.mTime) && isName(lFields[1], 8, isSessionChar) && isName(lFields[2], 32, isWindowChar) &&
                            parseNumber(lFields[3], lReading.mUsedPercent) && isPercent(lReading.mUsedPercent) && parseNumber(lFields[4], lReading.mResetsAt);
      return lIsValid ? std::optional{lReading} : std::nullopt;
    }

    /** A prepared statement, finalised when it goes out of scope. */
    using CStatement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

    /** Null if aSql does not compile. */
    CStatement prepare(sqlite3* aDatabase, const char* aSql)
    {
      sqlite3_stmt* lStatement = nullptr;
      sqlite3_prepare_v2(aDatabase, aSql, -1, &lStatement, nullptr);
      return CStatement{lStatement, sqlite3_finalize};
    }

    /** Runs constant SQL without parameters, ignoring any rows. */
    bool execute(sqlite3* aDatabase, const char* aSql)
    {
      return sqlite3_exec(aDatabase, aSql, nullptr, nullptr, nullptr) == SQLITE_OK;
    }

    /** The value of a pragma such as "PRAGMA user_version"; -1 if it cannot be read. */
    std::int64_t readPragma(sqlite3* aDatabase, const char* aSql)
    {
      const CStatement lStatement = prepare(aDatabase, aSql);
      return lStatement && sqlite3_step(lStatement.get()) == SQLITE_ROW ? sqlite3_column_int64(lStatement.get(), 0) : -1;
    }

    bool bindText(sqlite3_stmt* aStatement, const int aIndex, const std::string& aText)
    {
      return sqlite3_bind_text(aStatement, aIndex, aText.data(), static_cast<int>(aText.size()), SQLITE_TRANSIENT) == SQLITE_OK;
    }

    std::string columnText(sqlite3_stmt* aStatement, const int aColumn)
    {
      const unsigned char* lText = sqlite3_column_text(aStatement, aColumn);
      return lText != nullptr ? reinterpret_cast<const char*>(lText) : "";
    }

    /** Runs aInsert, prepared from INSERT_READING, for aReading. */
    bool insert(sqlite3_stmt* aInsert, const SReading& aReading)
    {
      sqlite3_reset(aInsert);
      return sqlite3_bind_int64(aInsert, 1, aReading.mTime) == SQLITE_OK && bindText(aInsert, 2, aReading.mSession) && bindText(aInsert, 3, aReading.mWindow) &&
             sqlite3_bind_double(aInsert, 4, aReading.mUsedPercent) == SQLITE_OK && sqlite3_bind_int64(aInsert, 5, aReading.mResetsAt) == SQLITE_OK &&
             sqlite3_step(aInsert) == SQLITE_DONE;
    }

    /** Runs aWork in a BEGIN IMMEDIATE transaction: committed if it returns true, else rolled back.
     * If aWork throws, closing the connection rolls back. */
    bool inTransaction(sqlite3* aDatabase, const std::function<bool()>& aWork)
    {
      if (!execute(aDatabase, "BEGIN IMMEDIATE"))
      {
        return false;
      }
      if (aWork() && execute(aDatabase, "COMMIT"))
      {
        return true;
      }
      execute(aDatabase, "ROLLBACK");
      return false;
    }

    /** Inserts the readings of the complete lines of the files, in order; lines that do not parse are skipped. */
    bool importCsvFiles(sqlite3* aDatabase, const std::vector<std::filesystem::path>& aFiles)
    {
      const CStatement lInsert = prepare(aDatabase, INSERT_READING);
      if (!lInsert)
      {
        return false;
      }
      for (const std::filesystem::path& lFile : aFiles)
      {
        std::ifstream lStream{lFile, std::ios::binary};
        if (!lStream.is_open())
        {
          return false; // tried again at the next open
        }
        const std::string lText{std::istreambuf_iterator<char>{lStream}, {}};
        const std::string_view lLines{lText};
        for (std::size_t lStart = 0, lEnd = lLines.find('\n'); lEnd != std::string_view::npos; lStart = lEnd + 1, lEnd = lLines.find('\n', lStart))
        {
          const std::optional<SReading> lReading = parseLine(lLines.substr(lStart, lEnd - lStart));
          if (lReading && !insert(lInsert.get(), *lReading))
          {
            return false;
          }
        }
      }
      return true;
    }

    /** Inserts the readings that are not repetitions and deletes those of more than KEPT_PERIOD
     * before the newest inserted; in a transaction. */
    bool insertNewReadings(sqlite3* aDatabase, const std::vector<SReading>& aReadings)
    {
      const CStatement lLast =
          prepare(aDatabase, "SELECT time, used, resets_at FROM readings WHERE session = ?1 AND window = ?2 ORDER BY time DESC, rowid DESC LIMIT 1");
      const CStatement lInsert = prepare(aDatabase, INSERT_READING);
      const CStatement lTrim = prepare(aDatabase, "DELETE FROM readings WHERE time < ?1");
      if (!lLast || !lInsert || !lTrim)
      {
        return false;
      }
      std::optional<std::int64_t> lNewest;
      for (const SReading& lReading : aReadings)
      {
        sqlite3_reset(lLast.get());
        if (!bindText(lLast.get(), 1, lReading.mSession) || !bindText(lLast.get(), 2, lReading.mWindow))
        {
          return false;
        }
        const int lStep = sqlite3_step(lLast.get());
        const bool lIsRepeat = lStep == SQLITE_ROW && lReading.mTime - sqlite3_column_int64(lLast.get(), 0) < REPEAT_PERIOD &&
                               sqlite3_column_double(lLast.get(), 1) == lReading.mUsedPercent && sqlite3_column_int64(lLast.get(), 2) == lReading.mResetsAt;
        if ((lStep != SQLITE_ROW && lStep != SQLITE_DONE) || (!lIsRepeat && !insert(lInsert.get(), lReading)))
        {
          return false;
        }
        lNewest = lIsRepeat ? lNewest : std::max(lNewest.value_or(lReading.mTime), lReading.mTime);
      }
      return !lNewest || (sqlite3_bind_int64(lTrim.get(), 1, *lNewest - KEPT_PERIOD) == SQLITE_OK && sqlite3_step(lTrim.get()) == SQLITE_DONE);
    }

    /** Creates the table in an empty database, with the readings of the CSV files of the directory,
     * and then deletes these; true if the database is at version 1 then, whoever created it. */
    bool createSchema(sqlite3* aDatabase, const std::filesystem::path& aDirectory)
    {
      std::vector<std::filesystem::path> lImported;
      const bool lIsDone = inTransaction(aDatabase, [&] {
        if (readPragma(aDatabase, "PRAGMA user_version") != 0)
        {
          return true; // created by another process meanwhile
        }
        lImported = listCsvFiles(aDirectory);
        return execute(aDatabase, SCHEMA) && importCsvFiles(aDatabase, lImported) && execute(aDatabase, "PRAGMA user_version = 1");
      });
      if (!lIsDone)
      {
        return false;
      }
      std::error_code lError;
      for (const std::filesystem::path& lFile : lImported)
      {
        std::filesystem::remove(lFile, lError);
      }
      return readPragma(aDatabase, "PRAGMA user_version") == 1;
    }

    /** The usage at a time by the steps; 0 before the first. */
    double usageAt(const std::vector<std::pair<std::int64_t, double>>& aSteps, const std::int64_t aTime)
    {
      double lUsage = 0;
      for (const auto& [lTime, lValue] : aSteps)
      {
        if (lTime > aTime)
        {
          break;
        }
        lUsage = lValue;
      }
      return lUsage;
    }
  }

  std::vector<SReading> parseStatusLine(const std::string_view aText, const std::int64_t aNow)
  {
    std::vector<SReading> lReadings;
    if (aText.size() > MAX_STATUS_INPUT)
    {
      return lReadings;
    }
    const nlohmann::json lRoot = nlohmann::json::parse(aText, nullptr, false); // discarded, not thrown, if invalid
    const auto lLimits = lRoot.is_object() ? lRoot.find("rate_limits") : lRoot.end();
    if (lLimits == lRoot.end() || !lLimits->is_object())
    {
      return lReadings;
    }
    std::string lSession;
    if (const auto lId = lRoot.find("session_id"); lId != lRoot.end() && lId->is_string())
    {
      std::ranges::copy_if(std::string_view{lId->get_ref<const std::string&>()}.substr(0, 8), std::back_inserter(lSession), isSessionChar);
    }
    lSession = lSession.empty() ? "-" : lSession;
    for (const auto& [lName, lWindow] : lLimits->items())
    {
      const std::optional<double> lUsed = getNumber(lWindow, "used_percentage");
      std::optional<double> lReset = getNumber(lWindow, "resets_at");
      if (!isName(lName, 32, isWindowChar) || !lUsed || !isPercent(*lUsed) || !lReset)
      {
        continue;
      }
      *lReset = *lReset >= 1e11 ? *lReset / 1000 : *lReset; // milliseconds
      if (*lReset < 1e11)
      {
        lReadings.push_back({aNow, lSession, lName, *lUsed, static_cast<std::int64_t>(*lReset)});
      }
    }
    return lReadings;
  }

  std::filesystem::path environment(const std::string_view aName)
  {
#ifdef _WIN32
    const std::wstring lName(aName.begin(), aName.end());
    std::wstring lValue(32767, L'\0');
    lValue.resize(GetEnvironmentVariableW(lName.c_str(), lValue.data(), static_cast<DWORD>(lValue.size())));
    return lValue;
#else
    const char* lValue = std::getenv(std::string{aName}.c_str());
    return lValue != nullptr ? lValue : "";
#endif
  }

  std::filesystem::path programPath([[maybe_unused]] const char* aArgument)
  {
#ifdef _WIN32
    std::wstring lPath(32767, L'\0');
    lPath.resize(GetModuleFileNameW(nullptr, lPath.data(), static_cast<DWORD>(lPath.size())));
    return lPath;
#else
#ifdef __APPLE__
    std::string lPath(4096, '\0');
    auto lSize = static_cast<std::uint32_t>(lPath.size());
    if (_NSGetExecutablePath(lPath.data(), &lSize) == 0)
    {
      lPath.resize(lPath.find('\0'));
      return std::filesystem::weakly_canonical(lPath);
    }
#endif
    return std::filesystem::weakly_canonical(std::filesystem::absolute(aArgument));
#endif
  }

  std::filesystem::path dataDirectory()
  {
    const std::filesystem::path lOverride = environment("CCTRACK_DATA_DIR");
    if (!lOverride.empty())
    {
      return lOverride;
    }
#ifdef _WIN32
    const std::filesystem::path lBase = environment("LOCALAPPDATA");
#elif defined(__APPLE__)
    const std::filesystem::path lHome = environment("HOME");
    const std::filesystem::path lBase = lHome.empty() ? lHome : lHome / "Library" / "Application Support";
#else
    const std::filesystem::path lHome = environment("HOME");
    const std::filesystem::path lState = environment("XDG_STATE_HOME");
    const std::filesystem::path lBase = !lState.empty() || lHome.empty() ? lState : lHome / ".local" / "state";
#endif
    return lBase.empty() ? lBase : lBase / "cctrack"; // empty: nowhere to keep readings
  }

  CReadingLog::CReadingLog(std::filesystem::path aDirectory) : mDirectory{std::move(aDirectory)}
  {
  }

  CReadingLog::~CReadingLog()
  {
    sqlite3_close(mDatabase); // every statement is finalised by then
  }

  bool CReadingLog::open(const bool aMayCreate)
  {
    if (mDatabase != nullptr)
    {
      return true;
    }
    static const int lInitialised = sqlite3_initialize(); // once, before the first open (SQLITE_OMIT_AUTOINIT)
    try
    {
      if (mDirectory.empty() || lInitialised != SQLITE_OK)
      {
        return false; // never the current directory
      }
      std::error_code lError;
      const std::filesystem::path lFile = mDirectory / "cctrack.db";
      if (aMayCreate)
      {
        std::filesystem::create_directories(mDirectory, lError);
      }
      // Without a database, loading creates one only to import the CSV files of version 0.1.0.
      const bool lMayCreate = aMayCreate || (!std::filesystem::exists(lFile, lError) && !listCsvFiles(mDirectory).empty());
      const int lFlags = SQLITE_OPEN_READWRITE | (lMayCreate ? SQLITE_OPEN_CREATE : 0);
      const std::u8string lName = lFile.u8string();
      std::int64_t lVersion = -1;
      if (sqlite3_open_v2(reinterpret_cast<const char*>(lName.c_str()), &mDatabase, lFlags, nullptr) == SQLITE_OK &&
          sqlite3_busy_timeout(mDatabase, BUSY_TIMEOUT) == SQLITE_OK)
      {
        lVersion = readPragma(mDatabase, "PRAGMA user_version");
      }
      // Any other version is a database of a newer cctrack: left as it is.
      if ((lVersion == 0 || lVersion == 1) && execute(mDatabase, "PRAGMA journal_mode=WAL") && execute(mDatabase, "PRAGMA synchronous=NORMAL") &&
          (lVersion == 1 || createSchema(mDatabase, mDirectory)))
      {
        return true;
      }
    }
    catch (const std::exception&)
    {
    }
    sqlite3_close(mDatabase);
    mDatabase = nullptr;
    return false;
  }

  bool CReadingLog::append(const std::vector<SReading>& aReadings)
  {
    return open(true) && (aReadings.empty() || inTransaction(mDatabase, [&] { return insertNewReadings(mDatabase, aReadings); }));
  }

  std::vector<SReading> CReadingLog::load(const std::int64_t aSince)
  {
    std::vector<SReading> lReadings;
    try
    {
      if (!open(false))
      {
        return lReadings;
      }
      const CStatement lSelect = prepare(mDatabase, "SELECT time, session, window, used, resets_at FROM readings WHERE time >= ?1 ORDER BY time, rowid");
      sqlite3_stmt* const lStatement = lSelect.get();
      int lStep = lStatement != nullptr && sqlite3_bind_int64(lStatement, 1, aSince) == SQLITE_OK ? sqlite3_step(lStatement) : SQLITE_ERROR;
      for (; lStep == SQLITE_ROW; lStep = sqlite3_step(lStatement))
      {
        lReadings.push_back({sqlite3_column_int64(lStatement, 0), columnText(lStatement, 1), columnText(lStatement, 2), sqlite3_column_double(lStatement, 3),
                             sqlite3_column_int64(lStatement, 4)});
      }
      if (lStep != SQLITE_DONE)
      {
        lReadings.clear();
      }
    }
    catch (const std::exception&)
    {
      lReadings.clear();
    }
    return lReadings;
  }

  bool CReadingLog::hasChanged()
  {
    const std::int64_t lVersion = open(false) ? readPragma(mDatabase, "PRAGMA data_version") : -1;
    const bool lHasChanged = lVersion != mDataVersion;
    mDataVersion = lVersion;
    return lHasChanged;
  }

  bool appendReadings(const std::filesystem::path& aDirectory, const std::vector<SReading>& aReadings)
  {
    return CReadingLog{aDirectory}.append(aReadings);
  }

  std::vector<SReading> loadReadings(const std::filesystem::path& aDirectory, const std::int64_t aSince)
  {
    return CReadingLog{aDirectory}.load(aSince);
  }

  SWindowView buildWindow(const std::vector<SReading>& aReadings, const std::string_view aWindow, const std::int64_t aLength, const std::int64_t aNow)
  {
    SWindowView lView;
    lView.mLength = aLength;
    lView.mNow = aNow;
    std::vector<SReading> lReadings;
    for (const SReading& lReading : aReadings)
    {
      if (lReading.mWindow == aWindow && lReading.mTime <= aNow && lReading.mResetsAt > lReading.mTime && lReading.mResetsAt <= lReading.mTime + aLength * 3 / 2)
      {
        lReadings.push_back(lReading);
      }
    }
    if (lReadings.empty())
    {
      return lView;
    }
    const std::int64_t lReset = std::max_element(lReadings.begin(), lReadings.end(), [](const SReading& aLeft, const SReading& aRight) {
                                  return aLeft.mResetsAt < aRight.mResetsAt;
                                })->mResetsAt;
    std::erase_if(lReadings, [&](const SReading& aReading) { return aReading.mResetsAt < lReset - RESET_TOLERANCE; });
    std::stable_sort(lReadings.begin(), lReadings.end(), [](const SReading& aLeft, const SReading& aRight) { return aLeft.mTime < aRight.mTime; });

    // Usage: the running maximum, so that stale readings cannot lower it, unless a session drops.
    std::map<std::string, double> lLastOfSession;
    double lUsage = 0;
    std::optional<std::int64_t> lDropTime;
    double lUsageAfterDrop = 0;
    for (const SReading& lReading : lReadings)
    {
      const auto lLast = lLastOfSession.find(lReading.mSession);
      if (lLast != lLastOfSession.end() && lReading.mUsedPercent <= lLast->second - DROP)
      {
        lUsage = lReading.mUsedPercent;
        lDropTime = lReading.mTime;
        lUsageAfterDrop = lUsage;
      }
      else
      {
        lUsage = std::max(lUsage, lReading.mUsedPercent);
      }
      lLastOfSession[lReading.mSession] = lReading.mUsedPercent;
      const double lShown = std::min(lUsage, 100.0); // the chart ends at 100 %
      if (lView.mSteps.empty() || lView.mSteps.back().second != lShown)
      {
        lView.mSteps.emplace_back(lReading.mTime, lShown);
      }
    }
    lView.mReset = lReset;
    lView.mStart = std::min(lReset - aLength, lReadings.front().mTime);
    lView.mUsedPercent = std::min(lUsage, 100.0);
    lView.mNewestReading = lReadings.back().mTime;
    if (lReset <= aNow)
    {
      lView.mState = EState::NoActiveWindow;
      return lView;
    }
    lView.mState = lUsage >= 100 ? EState::LimitReached : EState::Active;

    // The window average, from the last drop if there was one, and the recent pace.
    const std::int64_t lFloor = aLength <= DAY ? 15 * 60 : DAY;
    const auto lRate = [&](const double aUsageThen, const std::int64_t aThen) {
      return (lView.mUsedPercent - aUsageThen) * 3600 / static_cast<double>(std::max(aNow - aThen, lFloor));
    };
    const std::int64_t lAverageSince = lDropTime.value_or(lView.mStart);
    lView.mAverage = project(lView, lRate(lDropTime ? lUsageAfterDrop : 0, lAverageSince), lAverageSince);
    const std::int64_t lFirst = lView.mSteps.front().first;
    std::int64_t lFrom = std::max({aNow - (aLength <= DAY ? 30 * 60 : DAY), lView.mStart, lDropTime.value_or(lView.mStart)});
    if (lFrom < lFirst && (lFrom != lView.mStart || lFirst < lReset - aLength))
    {
      lFrom = lFirst; // the usage before the first reading is unknown, unless at the start of the window
    }
    lView.mRecent = project(lView, lRate(usageAt(lView.mSteps, lFrom), lFrom), lFrom);
    return lView;
  }

  SView buildView(const std::vector<SReading>& aReadings, const std::int64_t aNow)
  {
    SView lView{buildWindow(aReadings, "five_hour", SESSION_LENGTH, aNow), buildWindow(aReadings, "seven_day", WEEK_LENGTH, aNow)};
    // Without a 5-hour limit (after a change of plan), the status line input no longer has "five_hour": its readings
    // stop while the weekly ones go on. With one, an unchanged five_hour reading is skipped for less than
    // REPEAT_PERIOD only, so the newest is never that much older than the newest weekly one.
    std::int64_t lNewestSession = -1;
    std::int64_t lNewestWeekly = -1;
    for (const SReading& lReading : aReadings)
    {
      if (lReading.mTime <= aNow && lReading.mWindow == "five_hour")
      {
        lNewestSession = std::max(lNewestSession, lReading.mTime);
      }
      else if (lReading.mTime <= aNow && lReading.mWindow == "seven_day")
      {
        lNewestWeekly = std::max(lNewestWeekly, lReading.mTime);
      }
    }
    if (lView.mSession.mState != EState::NoData && lNewestWeekly - lNewestSession >= REPEAT_PERIOD)
    {
      lView.mSession = SWindowView{};
      lView.mSession.mLength = SESSION_LENGTH;
      lView.mSession.mNow = aNow;
    }
    // The recent pace leads while usage has changed lately in either window.
    const auto lHasRecentChange = [aNow](const SWindowView& aWindow) {
      return aWindow.mSteps.size() > 1 && aNow - aWindow.mSteps.back().first <= 30 * 60;
    };
    const bool lIsRecent = lHasRecentChange(lView.mSession) || lHasRecentChange(lView.mWeekly);
    lView.mSession.mIsRecentHeadline = lIsRecent;
    lView.mWeekly.mIsRecentHeadline = lIsRecent;
    return lView;
  }

  std::string formatStatusLine(const SView& aView)
  {
    std::string lLine;
    for (const auto& [lName, lWindow, lWithDay] : {std::tuple{"5h", &aView.mSession, false}, std::tuple{"7d", &aView.mWeekly, true}})
    {
      if (lWindow->mState == EState::NoData)
      {
        continue;
      }
      lLine += lLine.empty() ? "" : " · ";
      if (lWindow->mState == EState::NoActiveWindow)
      {
        lLine += std::format("{} --", lName);
        continue;
      }
      lLine += std::format("{} {:.0f}%", lName, lWindow->mUsedPercent);
      const SProjection& lHeadline = lWindow->mIsRecentHeadline ? lWindow->mRecent : lWindow->mAverage;
      if (lWindow->mState == EState::LimitReached)
      {
        lLine += " · resets " + formatWhen(lWindow->mReset, lWithDay);
      }
      else if (lHeadline.mRunsOutAt)
      {
        lLine += " · out " + formatWhen(*lHeadline.mRunsOutAt, lWithDay);
      }
      else
      {
        lLine += std::format(" · {:.0f}% at reset", std::min(lHeadline.mPercentAtReset, 100.0));
      }
    }
    return lLine.empty() ? "cctrack: no usage data" : lLine;
  }
}
