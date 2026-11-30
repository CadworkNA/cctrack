/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * Tests of the engine and the settings: plain checks, no framework. "cctrack-test <statusline.json>".
 */

#include "cctrack-engine.hh"
#include "cctrack-settings.hh"
#include "cctrack-tray.hh"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
  using namespace cctrack;

  int gFailures = 0;

// Variadic, so that commas in braces do not split the condition.
#define CHECK(...)                                                                 \
  if (!(__VA_ARGS__))                                                              \
  {                                                                                \
    std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
    ++gFailures;                                                                   \
  }

  constexpr std::int64_t RESET = 100000; // of the session windows of the tests; nominal start 82000
  constexpr std::int64_t WEEK_RESET = 1000000; // of the weekly ones; nominal start 395200

  SReading reading(const std::int64_t aTime, const char* aSession, const double aUsed, const std::int64_t aReset = RESET, const char* aWindow = "five_hour")
  {
    return {aTime, aSession, aWindow, aUsed, aReset};
  }

  bool isNear(const double aValue, const double aExpected)
  {
    return std::abs(aValue - aExpected) < 1e-9;
  }

  std::string readText(const std::filesystem::path& aFile)
  {
    std::ifstream lStream{aFile, std::ios::binary};
    return {std::istreambuf_iterator<char>{lStream}, {}};
  }

  void testParse(const std::filesystem::path& aFixture)
  {
    const std::vector<SReading> lReadings = parseStatusLine(readText(aFixture), 1000);
    CHECK(lReadings.size() == 2);
    CHECK(lReadings.size() == 2 && lReadings[0] == (SReading{1000, "00000000", "five_hour", 35, 1795303200}));
    CHECK(lReadings.size() == 2 && lReadings[1] == (SReading{1000, "00000000", "seven_day", 92, 1795381200}));

    const std::string lMilliseconds = R"({"session_id":"ab_cd!ef-1","rate_limits":{"five_hour":{"used_percentage":12.5,"resets_at":1795303200000}}})";
    CHECK(parseStatusLine(lMilliseconds, 7) == std::vector{SReading{7, "abcdef", "five_hour", 12.5, 1795303200}});

    const std::string lOneBad = R"({"rate_limits":{"five_hour":{"used_percentage":35,"resets_at":1},"seven_day":{"used_percentage":"9","resets_at":1}}})";
    CHECK(parseStatusLine(lOneBad, 7) == std::vector{SReading{7, "-", "five_hour", 35, 1}});

    for (const std::string lText : {"", "not json", "[1,2]", "{}", R"({"rate_limits":5})", R"({"rate_limits":{"five_hour":5}})",
                                    R"({"rate_limits":{"five_hour":{"used_percentage":35}}})",
                                    R"({"rate_limits":{"five_hour":{"used_percentage":-1,"resets_at":1}}})",
                                    R"({"rate_limits":{"five_hour":{"used_percentage":1001,"resets_at":1}}})",
                                    R"({"rate_limits":{"Five Hour":{"used_percentage":35,"resets_at":1}}})"})
    {
      CHECK(parseStatusLine(lText, 7).empty());
    }
    CHECK(parseStatusLine(std::string(MAX_STATUS_INPUT + 1, ' '), 7).empty());
  }

  /** An empty directory of its own under the temporary directory. */
  std::filesystem::path emptyDirectory(const char* aName)
  {
    const std::filesystem::path lDirectory = std::filesystem::temp_directory_path() / aName;
    std::filesystem::remove_all(lDirectory);
    std::filesystem::create_directories(lDirectory);
    return lDirectory;
  }

  void testLog()
  {
    const std::filesystem::path lDirectory = emptyDirectory("cctrack-test");
    const std::int64_t lTime = 1795290000; // 21 November 2026
    const SReading lSession = reading(lTime, "abcd1234", 35, lTime + 3600);
    const SReading lWeekly = reading(lTime, "abcd1234", 12.5, lTime + 86400, "seven_day");
    CHECK(loadReadings(lDirectory, 0).empty());
    CHECK(std::filesystem::is_empty(lDirectory)); // loading created nothing
    CHECK(appendReadings(lDirectory, {lSession, lWeekly}));
    CHECK(loadReadings(lDirectory, 0) == (std::vector{lSession, lWeekly}));

    // The same reading again: not within 5 minutes, but after.
    CHECK(appendReadings(lDirectory, {reading(lTime + 299, "abcd1234", 35, lTime + 3600)}));
    CHECK(loadReadings(lDirectory, 0).size() == 2);
    CHECK(appendReadings(lDirectory, {reading(lTime + 300, "abcd1234", 35, lTime + 3600)}));
    CHECK(loadReadings(lDirectory, 0) == (std::vector{lSession, lWeekly, reading(lTime + 300, "abcd1234", 35, lTime + 3600)}));
    CHECK(loadReadings(lDirectory, lTime + 1) == std::vector{reading(lTime + 300, "abcd1234", 35, lTime + 3600)});

    // A later reading deletes those of more than 90 days before it.
    const SReading lLater = reading(lTime + 90 * 86400 + 300, "abcd1234", 1, lTime + 90 * 86400 + 3600);
    CHECK(appendReadings(lDirectory, {lLater}));
    CHECK(loadReadings(lDirectory, 0) == (std::vector{reading(lTime + 300, "abcd1234", 35, lTime + 3600), lLater}));
    std::filesystem::remove_all(lDirectory);
  }

  void testImport()
  {
    // Two CSV files of version 0.1.0; the same time in both shows the order of the import.
    const std::filesystem::path lDirectory = emptyDirectory("cctrack-import-test");
    std::ofstream{lDirectory / "readings-2026-11.csv", std::ios::binary} << "1795290000,abcd1234,five_hour,35,1795293600\n"
                                                                             "garbage\n1795290400,abcd1234,five_hour,3";
    std::ofstream{lDirectory / "readings-2026-10.csv", std::ios::binary} << "1795290000,abcd1234,seven_day,12.5,1795376400\n";
    const std::vector lImported{reading(1795290000, "abcd1234", 12.5, 1795376400, "seven_day"), reading(1795290000, "abcd1234", 35, 1795293600)};
    CHECK(loadReadings(lDirectory, 0) == lImported);
    CHECK(!std::filesystem::exists(lDirectory / "readings-2026-10.csv") && !std::filesystem::exists(lDirectory / "readings-2026-11.csv"));

    // Only once: a CSV file found later is left alone.
    std::ofstream{lDirectory / "readings-2026-12.csv", std::ios::binary} << "1796083200,abcd1234,five_hour,1,1796086800\n";
    CHECK(appendReadings(lDirectory, {}));
    CHECK(loadReadings(lDirectory, 0) == lImported);
    CHECK(std::filesystem::exists(lDirectory / "readings-2026-12.csv"));
    std::filesystem::remove_all(lDirectory);
  }

  void testNewerDatabase()
  {
    const std::filesystem::path lDirectory = emptyDirectory("cctrack-newer-test");
    const std::filesystem::path lFile = lDirectory / "cctrack.db";
    CHECK(appendReadings(lDirectory, {reading(1795290000, "abcd1234", 35, 1795293600)}));
    CHECK(!std::filesystem::exists(lDirectory / "cctrack.db-wal")); // all in the file once closed
    {
      std::fstream lStream{lFile, std::ios::binary | std::ios::in | std::ios::out};
      lStream.seekp(63); // user_version: the big-endian 32-bit number at offset 60 of the header
      lStream.put('\2');
    }
    const std::string lBefore = readText(lFile);
    CHECK(!appendReadings(lDirectory, {reading(1795290300, "abcd1234", 36, 1795293600)}));
    CHECK(loadReadings(lDirectory, 0).empty());
    CHECK(readText(lFile) == lBefore);
    std::filesystem::remove_all(lDirectory);
  }

  void testChange()
  {
    const std::filesystem::path lDirectory = emptyDirectory("cctrack-change-test");
    {
      CReadingLog lWatcher{lDirectory};
      CReadingLog lWriter{lDirectory};
      CHECK(!lWatcher.hasChanged()); // no database yet
      CHECK(lWriter.append({reading(1795290000, "abcd1234", 35, 1795293600)}));
      CHECK(lWatcher.hasChanged()); // found
      CHECK(!lWatcher.hasChanged());
      CHECK(lWriter.append({reading(1795290060, "abcd1234", 36, 1795293600)}));
      CHECK(lWatcher.hasChanged());
      CHECK(!lWatcher.hasChanged());
      CHECK(lWatcher.load(0).size() == 2);
    }
    std::filesystem::remove_all(lDirectory);
  }

  void testWindow()
  {
    CHECK(buildWindow({}, "five_hour", SESSION_LENGTH, 90000).mState == EState::NoData);
    CHECK(buildWindow({reading(83000, "a", 10, 83000 + 27001)}, "five_hour", SESSION_LENGTH, 90000).mState == EState::NoData); // reset too far
    CHECK(buildWindow({reading(83000, "a", 10)}, "seven_day", WEEK_LENGTH, 90000).mState == EState::NoData);

    const SWindowView lEnded = buildWindow({reading(83000, "a", 10), reading(90000, "a", 20)}, "five_hour", SESSION_LENGTH, 100500);
    CHECK(lEnded.mState == EState::NoActiveWindow && lEnded.mReset == RESET && lEnded.mUsedPercent == 20);

    // A stale lower reading of another session and a reading of the window before do not count.
    const SWindowView lStale = buildWindow({reading(84000, "a", 50, RESET - 3600), reading(85000, "a", 30), reading(85500, "a", 30),
                                            reading(86000, "b", 20), reading(87000, "a", 32)},
                                           "five_hour", SESSION_LENGTH, 88000);
    CHECK(lStale.mState == EState::Active && lStale.mStart == 82000 && lStale.mReset == RESET && lStale.mNewestReading == 87000);
    CHECK(lStale.mSteps == (std::vector<std::pair<std::int64_t, double>>{{85000, 30}, {87000, 32}}) && lStale.mUsedPercent == 32);

    // A session dropping by 5 is a real drop, and the average is measured from it; by 4 it is not.
    const SWindowView lDrop = buildWindow({reading(85000, "a", 40), reading(86000, "a", 45), reading(87000, "a", 10), reading(88000, "a", 14)}, "five_hour",
                                          SESSION_LENGTH, 89000);
    CHECK(lDrop.mSteps == (std::vector<std::pair<std::int64_t, double>>{{85000, 40}, {86000, 45}, {87000, 10}, {88000, 14}}));
    CHECK(isNear(lDrop.mAverage.mRatePerHour, 4 * 3600 / 2000.0) && lDrop.mAverage.mSince == 87000);
    CHECK(isNear(lDrop.mRecent.mRatePerHour, 4 * 3600 / 1800.0) && lDrop.mRecent.mSince == 87200);
    CHECK(buildWindow({reading(85000, "a", 40), reading(86000, "a", 36)}, "five_hour", SESSION_LENGTH, 89000).mUsedPercent == 40);

    const SWindowView lLimit = buildWindow({reading(85000, "a", 100)}, "five_hour", SESSION_LENGTH, 89000);
    CHECK(lLimit.mState == EState::LimitReached);
  }

  void testRates()
  {
    // Session: the recent pace starts before the first reading, where usage is unknown.
    const SWindowView lSession = buildWindow({reading(83000, "a", 10), reading(84000, "a", 20)}, "five_hour", SESSION_LENGTH, 84500);
    CHECK(isNear(lSession.mAverage.mRatePerHour, 20 * 3600 / 2500.0) && lSession.mAverage.mSince == 82000);
    CHECK(isNear(lSession.mRecent.mRatePerHour, 10 * 3600 / 1500.0) && lSession.mRecent.mSince == 83000);

    // Session floor of 15 minutes; the recent pace from the start of the window, at 0.
    const SWindowView lEarly = buildWindow({reading(82100, "a", 5)}, "five_hour", SESSION_LENGTH, 82300);
    CHECK(isNear(lEarly.mAverage.mRatePerHour, 5 * 3600 / 900.0) && lEarly.mAverage.mSince == 82000);
    CHECK(isNear(lEarly.mRecent.mRatePerHour, 5 * 3600 / 900.0) && lEarly.mRecent.mSince == 82000);

    // Week: the recent pace over 24 hours, from the usage of the step then.
    const SWindowView lWeek = buildWindow({reading(400000, "a", 10, WEEK_RESET, "seven_day"), reading(500000, "a", 30, WEEK_RESET, "seven_day")},
                                          "seven_day", WEEK_LENGTH, 520000);
    CHECK(isNear(lWeek.mAverage.mRatePerHour, 30 * 3600 / 124800.0) && lWeek.mAverage.mSince == 395200);
    CHECK(isNear(lWeek.mRecent.mRatePerHour, 20 * 3600 / 86400.0) && lWeek.mRecent.mSince == 433600);

    // Weekly floor of 24 hours.
    const SWindowView lEarlyWeek = buildWindow({reading(396000, "a", 7, WEEK_RESET, "seven_day")}, "seven_day", WEEK_LENGTH, 400000);
    CHECK(isNear(lEarlyWeek.mAverage.mRatePerHour, 7 * 3600 / 86400.0) && lEarlyWeek.mAverage.mSince == 395200);
    CHECK(isNear(lEarlyWeek.mRecent.mRatePerHour, 7 * 3600 / 86400.0) && lEarlyWeek.mRecent.mSince == 395200);

    // The recent pace leads both windows while usage changed in the last 30 minutes.
    const std::vector<SReading> lReadings{reading(83000, "a", 10), reading(84000, "a", 20)};
    CHECK(buildView(lReadings, 84500).mWeekly.mIsRecentHeadline && !buildView(lReadings, 86000).mSession.mIsRecentHeadline);
  }

  void testProjection()
  {
    SWindowView lView;
    lView.mUsedPercent = 50;
    lView.mReset = 7200;
    const SProjection lRunsOut = project(lView, 30, 0);
    CHECK(isNear(lRunsOut.mPercentAtReset, 110) && lRunsOut.mRunsOutAt == 6000);
    const SProjection lLasts = project(lView, 10, 0);
    CHECK(isNear(lLasts.mPercentAtReset, 70) && !lLasts.mRunsOutAt);
    CHECK(!project(lView, 25, 0).mRunsOutAt); // reaches 100 % exactly at the reset
    const SProjection lIdle = project(lView, 0, 0);
    CHECK(isNear(lIdle.mPercentAtReset, 50) && !lIdle.mRunsOutAt);
  }

  void testStatusLine()
  {
    const std::int64_t lTime = 1795290000;
    SView lView;
    CHECK(formatStatusLine(lView) == "cctrack: no usage data");
    lView.mSession.mState = EState::NoActiveWindow;
    CHECK(formatStatusLine(lView) == "5h --");

    lView.mSession = {EState::Active, SESSION_LENGTH, 0, lTime + 3600, lTime, 45, {}, {}, {}, false, 0};
    lView.mSession.mAverage.mRunsOutAt = lTime + 1800;
    lView.mWeekly = {EState::Active, WEEK_LENGTH, 0, lTime + 86400, lTime, 71, {}, {}, {}, false, 0};
    lView.mWeekly.mAverage.mPercentAtReset = 87.4;
    CHECK(formatStatusLine(lView) == "5h 45% · out " + formatClock(lTime + 1800) + " · 7d 71% · 87% at reset");

    lView.mSession.mState = EState::LimitReached;
    lView.mSession.mUsedPercent = 100;
    lView.mWeekly.mState = EState::NoActiveWindow;
    CHECK(formatStatusLine(lView) == "5h 100% · resets " + formatClock(lTime + 3600) + " · 7d --");

    // A plan without a 5-hour limit: the week alone.
    const std::vector<SReading> lWeekOnly =
        parseStatusLine(R"({"session_id":"abcd1234","rate_limits":{"seven_day":{"used_percentage":40,"resets_at":1795376400}}})", lTime);
    const SView lWeekView = buildView(lWeekOnly, lTime);
    CHECK(lWeekView.mSession.mState == EState::NoData && lWeekView.mWeekly.mState == EState::Active);
    CHECK(formatStatusLine(lWeekView).starts_with("7d 40% · "));
    // After a change to such a plan: the session goes once weekly readings come without it for REPEAT_PERIOD.
    const std::int64_t lReset = lTime + 3600;
    const std::vector lChanged{reading(lTime - 600, "a", 10, lReset), reading(lTime - 600, "a", 30, lTime + 86400, "seven_day"),
                               reading(lTime, "a", 31, lTime + 86400, "seven_day")};
    CHECK(buildView(lChanged, lTime).mSession.mState == EState::NoData && formatStatusLine(buildView(lChanged, lTime)).starts_with("7d 31% · "));
    // Still a 5-hour limit while its unchanged reading is skipped as a repeat, for less than REPEAT_PERIOD.
    const std::vector lRepeat{reading(lTime - 299, "a", 10, lReset), reading(lTime - 299, "a", 30, lTime + 86400, "seven_day"),
                              reading(lTime, "a", 31, lTime + 86400, "seven_day")};
    CHECK(buildView(lRepeat, lTime).mSession.mState == EState::Active);
    CHECK(makeDemoView(EDemo::Weekly).mSession.mState == EState::NoData && makeDemoView(EDemo::Weekly).mWeekly.mState == EState::Active);
  }

  void testTrayIcon()
  {
    // The demo session runs out before its reset at the recent pace.
    CHECK(trayIconOf(makeDemoView(EDemo::Normal)) == (STrayIcon{44, ETrayState::Alert}));
    CHECK(trayIconOf(makeDemoView(EDemo::Limit)) == (STrayIcon{100, ETrayState::Alert}));
    CHECK(trayIconOf(makeDemoView(EDemo::Ended)) == (STrayIcon{0, ETrayState::NoData}));

    constexpr int SIZE = 32;
    const auto lPixel = [](const std::vector<std::uint8_t>& aImage, const int aX, const int aY) {
      return &aImage[static_cast<std::size_t>(aY * SIZE + aX) * 4];
    };
    const auto lIsBright = [&](const std::vector<std::uint8_t>& aImage, const int aX, const int aY) {
      return lPixel(aImage, aX, aY)[3] > 128 && lPixel(aImage, aX, aY)[0] > 180; // the track is grey
    };
    const std::vector<std::uint8_t> lEmpty = drawTrayIcon(SIZE, {0, ETrayState::Normal});
    const std::vector<std::uint8_t> lNoData = drawTrayIcon(SIZE, {100, ETrayState::NoData});
    const std::vector<std::uint8_t> lFull = drawTrayIcon(SIZE, {100, ETrayState::Normal});
    const std::vector<std::uint8_t> lHalf = drawTrayIcon(SIZE, {50, ETrayState::Alert});
    for (int lY = 0; lY < SIZE; ++lY)
    {
      for (int lX = 0; lX < SIZE; ++lX)
      {
        CHECK(!lIsBright(lEmpty, lX, lY) && !lIsBright(lNoData, lX, lY));
      }
    }
    CHECK(lIsBright(lFull, 3, 16));                           // 9 o'clock: the ring is closed
    CHECK(lIsBright(lHalf, 28, 16) && !lIsBright(lHalf, 3, 16)); // 3 o'clock, 9 o'clock
    for (const std::vector<std::uint8_t>* lImage : {&lEmpty, &lNoData, &lFull, &lHalf})
    {
      CHECK(lPixel(*lImage, 16, 16)[3] == 0 && lPixel(*lImage, 0, 0)[3] == 0 && lPixel(*lImage, SIZE - 1, 0)[3] == 0 &&
            lPixel(*lImage, 0, SIZE - 1)[3] == 0 && lPixel(*lImage, SIZE - 1, SIZE - 1)[3] == 0);
    }
  }

  bool throws(const auto& aFunction)
  {
    try
    {
      aFunction();
      return false;
    }
    catch (const std::runtime_error&)
    {
      return true;
    }
  }

  void testSettings()
  {
    CHECK(runsCctrackLine("C:/Users/you/AppData/Local/Programs/cctrack/cctrack-line.exe"));
    CHECK(runsCctrackLine(R"( "C:\Program Files\cctrack\CCTRACK-LINE.EXE" --x)"));
    CHECK(runsCctrackLine("cctrack-line"));
    CHECK(!runsCctrackLine("C:/tools/cctrackw-line.exe"));
    CHECK(!runsCctrackLine("npx ccstatusline"));
    CHECK(!runsCctrackLine(""));

    CHECK(statusLineCommand("C:/Programs/cctrack/cctrack-line.exe") == "C:/Programs/cctrack/cctrack-line.exe");
#ifdef _WIN32
    CHECK(statusLineCommand(L"C:\\Users\\Jean S\u00E9bastien\\cctrack-line.exe") == "\"C:/Users/Jean S\xC3\xA9" "bastien/cctrack-line.exe\"");
#endif

    const std::string lOurs = "C:/p/cctrack-line.exe";
    const SSettingsChange lNew = setStatusLine("", lOurs);
    CHECK(lNew.mChanged && lNew.mReplaced.empty() &&
          lNew.mSettings == "{\n  \"statusLine\": {\n    \"type\": \"command\",\n    \"command\": \"C:/p/cctrack-line.exe\"\n  }\n}\n");
    CHECK(!setStatusLine(lNew.mSettings, lOurs).mChanged);

    const std::string lOther = R"({"model":"opus","statusLine":{"type":"command","command":"other.exe","padding":1},"env":{}})";
    const SSettingsChange lReplace = setStatusLine(lOther, lOurs);
    CHECK(lReplace.mChanged && lReplace.mReplaced == R"({"type":"command","command":"other.exe","padding":1})");
    CHECK(lReplace.mSettings.find("\"model\"") < lReplace.mSettings.find("\"statusLine\"") &&
          lReplace.mSettings.find("\"statusLine\"") < lReplace.mSettings.find("\"env\"") &&
          lReplace.mSettings.find("padding") == std::string::npos);

    // Another cctrack-line is replaced without being kept, and the other settings of the status line stay.
    const SSettingsChange lMove = setStatusLine(R"({"statusLine":{"type":"command","command":"D:/old/cctrack-line.exe","padding":0}})", lOurs);
    CHECK(lMove.mChanged && lMove.mReplaced.empty() &&
          lMove.mSettings.find(lOurs) != std::string::npos && lMove.mSettings.find("padding") != std::string::npos);

    for (const char* lBad : {"[1]", "{\"a\":", "null", "nonsense"})
    {
      CHECK(throws([&] { setStatusLine(lBad, lOurs); }));
      CHECK(throws([&] { unsetStatusLine(lBad, ""); }));
    }

    const SSettingsChange lRestore = unsetStatusLine(lReplace.mSettings, lReplace.mReplaced);
    CHECK(lRestore.mChanged && lRestore.mSettings == "{\n  \"model\": \"opus\",\n  \"statusLine\": {\n    \"type\": \"command\",\n"
                                                     "    \"command\": \"other.exe\",\n    \"padding\": 1\n  },\n  \"env\": {}\n}\n");
    const SSettingsChange lRemove = unsetStatusLine(lNew.mSettings, "");
    CHECK(lRemove.mChanged && lRemove.mSettings == "{}\n");
    CHECK(!unsetStatusLine(lOther, "").mChanged);
    CHECK(!unsetStatusLine("{}", R"({"type":"command","command":"other.exe"})").mChanged);

    // On files: a replaced status line is kept in the data directory until it is put back.
    const std::filesystem::path lDirectory = emptyDirectory("cctrack-settings-test");
    const std::filesystem::path lFile = lDirectory / "claude" / "settings.json";
    const std::filesystem::path lData = lDirectory / "data";
    installStatusLine(lFile, lData, "C:/p/cctrack-line.exe");
    CHECK(readText(lFile) == lNew.mSettings && !std::filesystem::exists(lData / "statusline-replaced.json"));
    uninstallStatusLine(lFile, lData);
    CHECK(readText(lFile) == "{}\n");
    {
      std::ofstream{lFile, std::ios::binary} << lOther;
    }
    installStatusLine(lFile, lData, "C:/p/cctrack-line.exe");
    installStatusLine(lFile, lData, "C:/p/cctrack-line.exe");
    CHECK(readText(lFile) == lReplace.mSettings && readText(lData / "statusline-replaced.json") == lReplace.mReplaced);
    uninstallStatusLine(lFile, lData);
    CHECK(readText(lFile) == lRestore.mSettings && !std::filesystem::exists(lData / "statusline-replaced.json"));
    {
      std::ofstream{lFile, std::ios::binary} << "{\"a\":";
    }
    CHECK(throws([&] { installStatusLine(lFile, lData, "C:/p/cctrack-line.exe"); }) && readText(lFile) == "{\"a\":");
    CHECK(!fileHasCctrackStatusLine(lFile));
    std::filesystem::remove(lFile);
    CHECK(!fileHasCctrackStatusLine(lFile) && !fileHasCctrackStatusLine(""));
    installStatusLine(lFile, lData, "C:/p/cctrack-line.exe");
    CHECK(fileHasCctrackStatusLine(lFile));
    std::filesystem::remove_all(lDirectory);
  }

  void testStatusLineCheck()
  {
    CHECK(hasCctrackStatusLine(R"({"statusLine":{"type":"command","command":"/Applications/cctrack.app/Contents/MacOS/cctrack-line"}})"));
    CHECK(hasCctrackStatusLine("\xEF\xBB\xBF{\"statusLine\":{\"command\":\"\\\"C:/Program Files/cctrack/cctrack-line.exe\\\"\"}}"));
    CHECK(!hasCctrackStatusLine(R"({"statusLine":{"type":"command","command":"npx ccstatusline"}})"));
    CHECK(!hasCctrackStatusLine(R"({"statusLine":"cctrack-line"})"));
    CHECK(!hasCctrackStatusLine(R"({"model":"opus"})"));
    for (const char* lBad : {"", "[1]", "{\"a\":", "null", "nonsense"})
    {
      CHECK(!hasCctrackStatusLine(lBad));
    }
    CHECK(cctrackLineNextTo("/Applications/cctrack.app/Contents/MacOS/cctrack").filename().string().starts_with("cctrack-line"));
    CHECK(cctrackLineNextTo("/Applications/cctrack.app/Contents/MacOS/cctrack").parent_path() == "/Applications/cctrack.app/Contents/MacOS");
  }
}

int main(const int aArgumentCount, char** aArguments)
{
  if (aArgumentCount != 2)
  {
    std::fputs("usage: cctrack-test <statusline.json>\n", stderr);
    return 2;
  }
  testParse(aArguments[1]);
  testLog();
  testImport();
  testNewerDatabase();
  testChange();
  testWindow();
  testRates();
  testProjection();
  testStatusLine();
  testTrayIcon();
  testSettings();
  testStatusLineCheck();
  std::printf("%d failure(s)\n", gFailures);
  return gFailures == 0 ? 0 : 1;
}
