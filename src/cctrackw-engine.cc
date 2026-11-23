/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The status line parser, the CSV log, the usage windows and the status line text.
 */

#include "cctrackw-engine.hh"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <tuple>
#include <utility>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace cctrackw
{
  namespace
  {
    constexpr std::int64_t DAY = 24 * 3600;
    constexpr std::streamoff TAIL_BYTES = 4096;      // searched for the previous reading
    constexpr std::int64_t REPEAT_PERIOD = 5 * 60;   // an unchanged reading is written again after this
    constexpr std::int64_t RESET_TOLERANCE = 300;    // reset times this close are the same window
    constexpr double DROP = 5;                       // a session reporting this much less is a real drop
    constexpr int KEPT_MONTHS = 3;                   // older month files are deleted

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
    template <typename T>
    bool parseNumber(const std::string_view aText, T& aValue)
    {
      const auto [lEnd, lError] = std::from_chars(aText.data(), aText.data() + aText.size(), aValue);
      return lError == std::errc{} && lEnd == aText.data() + aText.size();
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

    /** The UTC month of a time as year * 12 + month - 1. */
    int monthOf(const std::int64_t aTime)
    {
      const std::chrono::year_month_day lDate{std::chrono::floor<std::chrono::days>(std::chrono::sys_seconds{std::chrono::seconds{aTime}})};
      return static_cast<int>(lDate.year()) * 12 + static_cast<int>(static_cast<unsigned>(lDate.month())) - 1;
    }

    std::filesystem::path fileOfMonth(const std::filesystem::path& aDirectory, const int aMonth)
    {
      return aDirectory / std::format("readings-{:04}-{:02}.csv", aMonth / 12, aMonth % 12 + 1);
    }

    /** The month files of a directory as (month, path), oldest first. */
    std::vector<std::pair<int, std::filesystem::path>> listMonthFiles(const std::filesystem::path& aDirectory)
    {
      std::vector<std::pair<int, std::filesystem::path>> lFiles;
      std::error_code lError;
      for (std::filesystem::directory_iterator lEntry{aDirectory, lError}, lEnd; !lError && lEntry != lEnd; lEntry.increment(lError))
      {
        const std::string lName = lEntry->path().filename().string();
        int lYear = 0;
        int lMonth = 0;
        if (lName.size() == 20 && lName.starts_with("readings-") && lName.ends_with(".csv") && lName[13] == '-' &&
            parseNumber(std::string_view{lName}.substr(9, 4), lYear) && parseNumber(std::string_view{lName}.substr(14, 2), lMonth) && lMonth >= 1 &&
            lMonth <= 12)
        {
          lFiles.emplace_back(lYear * 12 + lMonth - 1, lEntry->path());
        }
      }
      std::sort(lFiles.begin(), lFiles.end());
      return lFiles;
    }

    /** At most the last aMaxBytes of a file, from the start of a line; empty if it cannot be read. */
    std::string readFile(const std::filesystem::path& aFile, const std::streamoff aMaxBytes)
    {
      std::ifstream lStream{aFile, std::ios::binary | std::ios::ate};
      const std::streamoff lSize = lStream.tellg();
      if (lSize <= 0)
      {
        return {};
      }
      const std::streamoff lCount = std::min(lSize, aMaxBytes);
      std::string lText(static_cast<std::size_t>(lCount), '\0');
      lStream.seekg(lSize - lCount);
      lStream.read(lText.data(), lCount);
      lText.resize(static_cast<std::size_t>(lStream.gcount()));
      if (lCount < lSize)
      {
        lText.erase(0, lText.find('\n') + 1); // a cut first line; nothing if there is no line end
      }
      return lText;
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

    /** Adds the readings of the complete lines of aText taken at aSince or later. */
    void parseLines(const std::string_view aText, const std::int64_t aSince, std::vector<SReading>& aReadings)
    {
      for (std::size_t lStart = 0, lEnd = aText.find('\n'); lEnd != std::string_view::npos; lStart = lEnd + 1, lEnd = aText.find('\n', lStart))
      {
        const std::optional<SReading> lReading = parseLine(aText.substr(lStart, lEnd - lStart));
        if (lReading && lReading->mTime >= aSince)
        {
          aReadings.push_back(*lReading);
        }
      }
    }

    /** Appends with one write, atomic towards other processes appending to the same file. */
    bool appendText(const std::filesystem::path& aFile, const std::string& aText)
    {
#ifdef _WIN32
      const HANDLE lFile = CreateFileW(aFile.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (lFile == INVALID_HANDLE_VALUE)
      {
        return false;
      }
      DWORD lWritten = 0;
      const bool lIsDone = WriteFile(lFile, aText.data(), static_cast<DWORD>(aText.size()), &lWritten, nullptr) != 0 && lWritten == aText.size();
      CloseHandle(lFile);
      return lIsDone;
#else
      const int lFile = ::open(aFile.c_str(), O_WRONLY | O_APPEND | O_CREAT, 0644);
      if (lFile < 0)
      {
        return false;
      }
      const bool lIsDone = ::write(lFile, aText.data(), aText.size()) == static_cast<ssize_t>(aText.size());
      ::close(lFile);
      return lIsDone;
#endif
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
    if (aText.size() > MAX_INPUT)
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

  std::filesystem::path dataDirectory()
  {
    const std::filesystem::path lOverride = environment("CCTRACKW_DATA_DIR");
    if (!lOverride.empty())
    {
      return lOverride;
    }
#ifdef _WIN32
    const std::filesystem::path lBase = environment("LOCALAPPDATA");
#else
    const std::filesystem::path lHome = environment("HOME");
    const std::filesystem::path lState = environment("XDG_STATE_HOME");
    const std::filesystem::path lBase = !lState.empty() || lHome.empty() ? lState : lHome / ".local" / "state";
#endif
    return lBase.empty() ? lBase : lBase / "cctrackw"; // empty: nowhere to keep readings
  }

  std::filesystem::path monthFile(const std::filesystem::path& aDirectory, const std::int64_t aTime)
  {
    return fileOfMonth(aDirectory, monthOf(aTime));
  }

  bool appendReadings(const std::filesystem::path& aDirectory, const std::vector<SReading>& aReadings)
  {
    try
    {
      if (aDirectory.empty())
      {
        return false; // never the current directory
      }
      std::error_code lError;
      std::filesystem::create_directories(aDirectory, lError);
      std::map<int, std::string> lLines; // by month
      for (const SReading& lReading : aReadings)
      {
        const int lMonth = monthOf(lReading.mTime);
        std::vector<SReading> lTail;
        parseLines(readFile(fileOfMonth(aDirectory, lMonth), TAIL_BYTES), std::numeric_limits<std::int64_t>::min(), lTail);
        const auto lLast = std::find_if(lTail.rbegin(), lTail.rend(), [&](const SReading& aOld) {
          return aOld.mSession == lReading.mSession && aOld.mWindow == lReading.mWindow;
        });
        if (lLast == lTail.rend() || lLast->mUsedPercent != lReading.mUsedPercent || lLast->mResetsAt != lReading.mResetsAt ||
            lReading.mTime - lLast->mTime >= REPEAT_PERIOD)
        {
          lLines[lMonth] += std::format("{},{},{},{},{}\n", lReading.mTime, lReading.mSession, lReading.mWindow, lReading.mUsedPercent, lReading.mResetsAt);
        }
      }
      bool lIsDone = true;
      for (const auto& [lMonth, lText] : lLines)
      {
        const std::filesystem::path lFile = fileOfMonth(aDirectory, lMonth);
        const bool lIsNew = !std::filesystem::exists(lFile, lError);
        const bool lIsWritten = appendText(lFile, lText);
        if (lIsNew && lIsWritten)
        {
          for (const auto& [lOldMonth, lOldFile] : listMonthFiles(aDirectory))
          {
            if (lOldMonth < lMonth - KEPT_MONTHS)
            {
              std::filesystem::remove(lOldFile, lError);
            }
          }
        }
        lIsDone = lIsDone && lIsWritten;
      }
      return lIsDone;
    }
    catch (const std::exception&)
    {
      return false;
    }
  }

  std::vector<SReading> loadReadings(const std::filesystem::path& aDirectory, const std::int64_t aSince)
  {
    std::vector<SReading> lReadings;
    try
    {
      if (aDirectory.empty())
      {
        return lReadings;
      }
      for (const auto& [lMonth, lFile] : listMonthFiles(aDirectory))
      {
        if (lMonth >= monthOf(aSince))
        {
          parseLines(readFile(lFile, std::numeric_limits<std::streamoff>::max()), aSince, lReadings);
        }
      }
    }
    catch (const std::exception&)
    {
    }
    return lReadings;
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
    return lLine.empty() ? "cctrackw: no usage data" : lLine;
  }
}
