/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * cctrack: Claude Code subscription usage in a window, one panel per usage window.
 * "--screenshot <file.png>" draws it in a window that is never shown, saves it and quits.
 * "--tray" starts with the window hidden in the tray; "--tray-shot <file.png>" saves the tray icon
 * at several sizes, without any window.
 */

#include "cctrack-chart.hh"
#include "cctrack-engine.hh"
#include "cctrack-settings.hh"
#include "cctrack-tray.hh"
#include "cctrack-view.hh"

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <GLFW/glfw3.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <functional>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

namespace
{
  using namespace cctrack;

  constexpr float FONT_SIZE = 15.0F;
  constexpr float BIG_FONT_SIZE = 30.0F;
  constexpr int SCREENSHOT_FRAME = 4;  // the layout and the fonts settle in the first frames
  constexpr int FRAMES_PER_EVENT = 3;  // a change made in a frame shows in the next ones
  constexpr double IDLE_PERIOD = 1.0;  // seconds between frames without events
  constexpr int EXIT_NO_WINDOW = 3;    // no window or no OpenGL 3, as on a machine without a graphics driver

  constexpr std::string_view USAGE{
      "usage: cctrack [--demo [empty|limit|ended|weekly]] [--now <epoch>] [--screenshot <file.png>] [--size <W>x<H>] "
      "[--view session|weekly|both] [--scale <f>] [--tray] [--tray-shot <file.png>]\n"};

  struct SOptions
  {
    std::optional<EDemo> mDemo;       // without, the view comes from the log
    std::optional<std::int64_t> mNow; // instead of the clock, for tests and screenshots
    std::optional<std::string> mScreenshot;
    std::optional<std::string> mTrayShot;
    bool mIsInTray{false}; // the window hidden at the start
    int mWidth{1100};
    int mHeight{800};
    int mShow{3}; // as the keys: 1 session, 2 weekly, 3 both
    std::optional<float> mScale;
  };

  struct SFonts
  {
    ImFont* mRegular{nullptr};
    ImFont* mBold{nullptr};
  };

  /** The offer to make cctrack-line Claude Code's status line, shown above the panels while it is not. */
  struct SOffer
  {
    std::filesystem::path mSettingsFile;
    std::filesystem::path mLine;     // the cctrack-line to make the status line command
    std::int64_t mCheckedAt{-1};     // the settings are read again once a second
    bool mHasStatusLine{true};
    bool mIsClosed{false};           // until cctrack starts again
    std::int64_t mInstalledAt{0};    // by the offer: a note until the next reading, 0 for none
    std::string mError;              // of the last attempt
  };

  /** What every drawing function of a frame needs. */
  struct SFrame
  {
    ImDrawList& mDrawList;
    SFonts mFonts;
    float mScale;
    SColours mColours;
  };

  std::optional<SOptions> parseArguments(const std::span<char*> aArguments)
  {
    SOptions lOptions;
    try
    {
      for (std::size_t lIndex = 1; lIndex < aArguments.size(); ++lIndex)
      {
        const std::string lArgument{aArguments[lIndex]};
        const std::string lValue{lIndex + 1 < aArguments.size() ? aArguments[lIndex + 1] : ""};
        std::size_t lEnd = 0;
        if (lArgument == "--demo")
        {
          lOptions.mDemo = lValue == "empty" ? EDemo::Empty : lValue == "limit" ? EDemo::Limit : lValue == "ended" ? EDemo::Ended
                                                                                                         : lValue == "weekly" ? EDemo::Weekly : EDemo::Normal;
          lIndex += lOptions.mDemo != EDemo::Normal ? 1 : 0;
          continue;
        }
        if (lArgument == "--tray")
        {
          lOptions.mIsInTray = true;
          continue;
        }
        ++lIndex;
        if (lArgument == "--screenshot" && !lValue.empty())
        {
          lOptions.mScreenshot = lValue;
        }
        else if (lArgument == "--tray-shot" && !lValue.empty())
        {
          lOptions.mTrayShot = lValue;
        }
        else if (lArgument == "--now")
        {
          lOptions.mNow = std::stoll(lValue);
        }
        else if (lArgument == "--size")
        {
          lOptions.mWidth = std::stoi(lValue, &lEnd);
          lOptions.mHeight = lValue.at(lEnd) == 'x' ? std::stoi(lValue.substr(lEnd + 1)) : 0;
        }
        else if (lArgument == "--view" && (lValue == "session" || lValue == "weekly" || lValue == "both"))
        {
          lOptions.mShow = lValue == "session" ? 1 : lValue == "weekly" ? 2 : 3;
        }
        else if (lArgument == "--scale")
        {
          lOptions.mScale = std::stof(lValue);
        }
        else
        {
          return std::nullopt;
        }
      }
    }
    catch (const std::exception&) // a number that is none
    {
      return std::nullopt;
    }
    const bool lIsScaleValid = !lOptions.mScale || (*lOptions.mScale >= 0.5F && *lOptions.mScale <= 4);
    return lOptions.mWidth >= 100 && lOptions.mHeight >= 100 && lIsScaleValid ? std::optional{lOptions} : std::nullopt;
  }

  /** A font file, and the face in it for a collection (.ttc). */
  struct SFontFile
  {
    std::filesystem::path mPath;
    unsigned int mFace{0};
  };

  /** The first of aFiles that exists, or null. */
  ImFont* loadFont(ImFontAtlas& aAtlas, const std::initializer_list<SFontFile> aFiles)
  {
    for (const SFontFile& lFile : aFiles)
    {
      std::error_code lError;
      if (!lFile.mPath.empty() && std::filesystem::is_regular_file(lFile.mPath, lError))
      {
        ImFontConfig lConfig;
        lConfig.FontNo = lFile.mFace;
        return aAtlas.AddFontFromFileTTF(lFile.mPath.string().c_str(), FONT_SIZE, &lConfig);
      }
    }
    return nullptr;
  }

  /** Segoe UI and its semibold cut on Windows, Helvetica Neue (or Arial) and its bold one on macOS, or the default
   * font of ImGui where they are missing. */
  SFonts loadFonts()
  {
    ImFontAtlas& lAtlas = *ImGui::GetIO().Fonts;
#ifdef _WIN32
    std::filesystem::path lFolder;
    char lWindows[MAX_PATH]{};
    if (GetWindowsDirectoryA(lWindows, MAX_PATH) != 0)
    {
      lFolder = std::filesystem::path{lWindows} / "Fonts";
    }
    SFonts lFonts{loadFont(lAtlas, {{lFolder.empty() ? lFolder : lFolder / "segoeui.ttf"}}),
                  loadFont(lAtlas, {{lFolder.empty() ? lFolder : lFolder / "seguisb.ttf"}})};
#elif defined(__APPLE__)
    const std::filesystem::path lSystem = "/System/Library/Fonts";
    SFonts lFonts{loadFont(lAtlas, {{lSystem / "HelveticaNeue.ttc", 0}, {lSystem / "Supplemental" / "Arial.ttf"}}),
                  loadFont(lAtlas, {{lSystem / "HelveticaNeue.ttc", 1}, {lSystem / "Supplemental" / "Arial Bold.ttf"}})};
#else
    SFonts lFonts;
#endif
    lFonts.mRegular = lFonts.mRegular != nullptr ? lFonts.mRegular : lAtlas.AddFontDefault();
    lFonts.mBold = lFonts.mBold != nullptr ? lFonts.mBold : lFonts.mRegular;
    return lFonts;
  }

  void applyStyle(const float aScale, const SColours& aColours)
  {
    ImGuiStyle& lStyle = ImGui::GetStyle();
    lStyle = ImGuiStyle{}; // dark, unscaled
    lStyle.WindowBorderSize = 0;
    lStyle.PopupRounding = 6;
    lStyle.WindowPadding = {10, 8};
    lStyle.Colors[ImGuiCol_WindowBg] = ImGui::ColorConvertU32ToFloat4(aColours.mBackground);
    lStyle.Colors[ImGuiCol_PopupBg] = ImVec4{0.13F, 0.14F, 0.17F, 0.96F};
    lStyle.Colors[ImGuiCol_Border] = ImGui::ColorConvertU32ToFloat4(aColours.mPanelBorder);
    lStyle.Colors[ImGuiCol_Text] = ImGui::ColorConvertU32ToFloat4(aColours.mText);
    lStyle.Colors[ImGuiCol_Button] = ImVec4{0.27F, 0.55F, 0.94F, 0.55F};
    lStyle.Colors[ImGuiCol_ButtonHovered] = ImVec4{0.27F, 0.55F, 0.94F, 0.80F};
    lStyle.Colors[ImGuiCol_ButtonActive] = ImVec4{0.27F, 0.55F, 0.94F, 1.0F};
    lStyle.FrameRounding = 4;
    lStyle.ScaleAllSizes(aScale);
    lStyle.FontSizeBase = FONT_SIZE;
    lStyle.FontScaleDpi = aScale;
  }

  float textWidth(ImFont* aFont, const float aSize, const std::string& aText)
  {
    return aFont->CalcTextSizeA(aSize, FLT_MAX, 0, aText.c_str()).x;
  }

  /** Draws text with its baseline at aBaseline, so that different sizes line up; returns its right end. */
  float text(const SFrame& aFrame, ImFont* aFont, const float aSize, const float aX, const float aBaseline, const ImU32 aColour, const std::string& aText)
  {
    const float lTop = std::round(aBaseline - aFont->GetFontBaked(aSize)->Ascent);
    aFrame.mDrawList.AddText(aFont, aSize, {std::round(aX), lTop}, aColour, aText.c_str());
    return aX + textWidth(aFont, aSize, aText);
  }

  std::string formatRate(const double aRatePerHour, const bool aIsDaily)
  {
    return aIsDaily ? std::format("{:.0f} %/day", aRatePerHour * 24) : std::format("{:.0f} %/h", aRatePerHour);
  }

  std::string formatOutcome(const SWindowView& aView, const SProjection& aProjection, const bool aIsDaily)
  {
    if (aProjection.mRunsOutAt && *aProjection.mRunsOutAt < aView.mReset)
    {
      return std::format("out at {}, {} before reset", formatWhen(*aProjection.mRunsOutAt, aIsDaily),
                         formatDuration(aView.mReset - *aProjection.mRunsOutAt));
    }
    return std::format("{:.0f} % at reset", std::min(aProjection.mPercentAtReset, 100.0));
  }

  void drawPanel(const SFrame& aFrame, const char* aTitle, const SWindowView& aView, const ImVec2 aMin, const ImVec2 aMax)
  {
    const float lScale = aFrame.mScale;
    const SColours& lColours = aFrame.mColours;
    const float lFont = FONT_SIZE * lScale;
    const float lBigFont = BIG_FONT_SIZE * lScale;
    const bool lIsDaily = aView.mLength > 24 * 3600;
    const bool lHasWindow = aView.mState == EState::Active || aView.mState == EState::LimitReached;
    aFrame.mDrawList.AddRectFilled(aMin, aMax, lColours.mPanel, 10 * lScale);
    aFrame.mDrawList.AddRect(aMin, aMax, lColours.mPanelBorder, 10 * lScale, 0, lScale);
    const ImVec2 lMin{aMin.x + 20 * lScale, aMin.y + 12 * lScale};
    const ImVec2 lMax{aMax.x - 20 * lScale, aMax.y - 12 * lScale};

    // Header: title, percentage, gauge, reset; the title alone, and a message, without a window.
    const float lBaseline = lMin.y + aFrame.mFonts.mBold->GetFontBaked(lBigFont)->Ascent;
    float lX = text(aFrame, aFrame.mFonts.mBold, lFont, lMin.x, lBaseline, lColours.mText, aTitle) + 16 * lScale;
    const ImVec2 lChartMin{lMin.x, std::round(lBaseline + 12 * lScale)};
    if (!lHasWindow)
    {
      const char* lMessage = aView.mState == EState::NoData ? "No usage data yet" : "No active window · a new one starts with the next message";
      const float lWidth = textWidth(aFrame.mFonts.mRegular, lFont, lMessage);
      text(aFrame, aFrame.mFonts.mRegular, lFont, (lMin.x + lMax.x - lWidth) / 2, (lChartMin.y + lMax.y + lFont) / 2, lColours.mDimText, lMessage);
      return;
    }
    lX = text(aFrame, aFrame.mFonts.mBold, lBigFont, lX, lBaseline, lColours.mText, std::format("{:.0f} %", aView.mUsedPercent)) + 20 * lScale;
    const std::string lReset = std::format("resets {} (in {})", formatWhen(aView.mReset, lIsDaily), formatDuration(aView.mReset - aView.mNow));
    const float lRight = lMax.x - textWidth(aFrame.mFonts.mRegular, lFont, lReset);
    text(aFrame, aFrame.mFonts.mRegular, lFont, lRight, lBaseline, lColours.mDimText, lReset);
    const float lGaugeRight = std::min(lRight - 28 * lScale, lX + 360 * lScale);
    if (lGaugeRight - lX > 40 * lScale)
    {
      const float lTop = std::round(lBaseline - lFont * 0.35F - 3 * lScale);
      const float lBottom = lTop + std::round(6 * lScale);
      const float lUsed = static_cast<float>(std::clamp(aView.mUsedPercent, 0.0, 100.0) / 100);
      const ImU32 lAccent = aView.mState == EState::LimitReached ? lColours.mRunOut : lColours.mUsage;
      aFrame.mDrawList.AddRectFilled({lX, lTop}, {lGaugeRight, lBottom}, lColours.mGaugeTrack, 3 * lScale);
      aFrame.mDrawList.AddRectFilled({lX, lTop}, {std::max(lX + 6 * lScale, lX + (lGaugeRight - lX) * lUsed), lBottom}, lAccent, 3 * lScale);
    }

    // The chart and the predictions below it.
    const float lLineHeight = std::round(lFont * 1.45F);
    const float lLines = aView.mState == EState::Active ? 2.0F : 1.0F;
    drawChart(aFrame.mDrawList, aView, lChartMin, {lMax.x, lMax.y - lLines * lLineHeight - 6 * lScale}, lScale, lColours);
    float lLineBaseline = std::round(lMax.y - (lLines - 1) * lLineHeight - lFont * 0.3F); // of the first line
    if (aView.mState == EState::LimitReached)
    {
      text(aFrame, aFrame.mFonts.mRegular, lFont, lMin.x, lLineBaseline, lColours.mRunOut, "limit reached · resets " + formatWhen(aView.mReset, lIsDaily));
      return;
    }
    const float lColumn = lMin.x + textWidth(aFrame.mFonts.mRegular, lFont, "window average") + 18 * lScale;
    const std::string lRecent = std::format("{} over the last {} · {}", formatRate(aView.mRecent.mRatePerHour, lIsDaily),
                                            formatDuration(aView.mNow - aView.mRecent.mSince), formatOutcome(aView, aView.mRecent, lIsDaily));
    const std::string lAverage = std::format("{} since {} · {}", formatRate(aView.mAverage.mRatePerHour, lIsDaily),
                                             formatWhen(aView.mAverage.mSince, lIsDaily), formatOutcome(aView, aView.mAverage, lIsDaily));
    text(aFrame, aFrame.mFonts.mRegular, lFont, lMin.x, lLineBaseline, lColours.mRecent, "recent pace");
    text(aFrame, aFrame.mFonts.mRegular, lFont, lColumn, lLineBaseline, lColours.mText, lRecent);
    lLineBaseline += lLineHeight;
    text(aFrame, aFrame.mFonts.mRegular, lFont, lMin.x, lLineBaseline, lColours.mAverage, "window average");
    text(aFrame, aFrame.mFonts.mRegular, lFont, lColumn, lLineBaseline, lColours.mText, lAverage);
  }

  /** Whether the offer has anything to show at aNow, after reading the settings again if a second has passed. */
  bool updateOffer(SOffer& aOffer, const SView& aView)
  {
    const std::int64_t lNow = aView.mSession.mNow;
    if (lNow != aOffer.mCheckedAt)
    {
      aOffer.mHasStatusLine = fileHasCctrackStatusLine(aOffer.mSettingsFile);
      aOffer.mCheckedAt = lNow;
    }
    const std::int64_t lNewest = std::max(aView.mSession.mNewestReading, aView.mWeekly.mNewestReading);
    if (aOffer.mInstalledAt != 0 && (lNewest >= aOffer.mInstalledAt || !aOffer.mHasStatusLine))
    {
      aOffer.mInstalledAt = 0; // the note has done its job, or the status line was changed again
    }
    return !aOffer.mIsClosed && (!aOffer.mHasStatusLine || aOffer.mInstalledAt != 0);
  }

  void installFromOffer(SOffer& aOffer, const std::int64_t aNow)
  {
    try
    {
      std::error_code lError;
      if (!std::filesystem::is_regular_file(aOffer.mLine, lError))
      {
        throw std::runtime_error("cctrack-line is not next to cctrack");
      }
      installStatusLine(aOffer.mSettingsFile, dataDirectory(), aOffer.mLine);
      aOffer.mError.clear();
      aOffer.mHasStatusLine = fileHasCctrackStatusLine(aOffer.mSettingsFile);
      aOffer.mInstalledAt = aOffer.mHasStatusLine ? aNow : 0;
    }
    catch (const std::exception& lException)
    {
      aOffer.mError = lException.what();
    }
  }

  /** The offer in the rectangle aMin-aMax: a line of text and its buttons. */
  void drawOffer(const SFrame& aFrame, SOffer& aOffer, const std::int64_t aNow, const ImVec2 aMin, const ImVec2 aMax)
  {
    const float lScale = aFrame.mScale;
    const float lFont = FONT_SIZE * lScale;
    const bool lIsOffered = !aOffer.mHasStatusLine;
    const ImU32 lAccent = !aOffer.mError.empty() ? aFrame.mColours.mRunOut : aFrame.mColours.mNow;
    aFrame.mDrawList.AddRectFilled(aMin, aMax, (lAccent & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, 36), 8 * lScale);
    aFrame.mDrawList.AddRect(aMin, aMax, lAccent, 8 * lScale, 0, lScale);

    // The buttons from the right, then the text in what is left of the line.
    const float lGap = 8 * lScale;
    const float lButtonTop = std::round((aMin.y + aMax.y - ImGui::GetFrameHeight()) / 2);
    float lRight = aMax.x - 10 * lScale;
    const auto lButton = [&](const char* aLabel) {
      lRight -= ImGui::CalcTextSize(aLabel, nullptr, true).x + 2 * ImGui::GetStyle().FramePadding.x;
      ImGui::SetCursorScreenPos({lRight, lButtonTop});
      lRight -= lGap;
      return ImGui::Button(aLabel);
    };
    if (lButton("\u00D7##close-offer"))
    {
      aOffer.mIsClosed = true;
    }
    ImGui::SetItemTooltip(lIsOffered ? "Hide until cctrack starts again" : "Hide");
    if (lIsOffered && lButton(aOffer.mError.empty() ? "Make it cctrack-line##install" : "Try again##install"))
    {
      installFromOffer(aOffer, aNow);
    }
    if (lIsOffered)
    {
      ImGui::SetItemTooltip("Sets the status line command in %s.\nA status line it replaces is kept, and put back by cctrack-line --uninstall.",
                            [&] { const std::u8string lPath = aOffer.mSettingsFile.u8string(); return std::string{lPath.begin(), lPath.end()}; }().c_str());
    }
    const std::string lText = !aOffer.mError.empty() ? "Could not set the status line: " + aOffer.mError
                              : lIsOffered ? "Claude Code's status line is not cctrack-line, which records the usage cctrack shows."
                                           : "cctrack-line is now Claude Code's status line: readings start with the next response.";
    const float lBaseline = std::round((aMin.y + aMax.y + lFont * 0.7F) / 2);
    aFrame.mDrawList.PushClipRect(aMin, {lRight, aMax.y}, true);
    text(aFrame, aFrame.mFonts.mRegular, lFont, aMin.x + 14 * lScale, lBaseline, !aOffer.mError.empty() ? lAccent : aFrame.mColours.mText, lText);
    aFrame.mDrawList.PopClipRect();
  }

  void drawWindow(const SFrame& aFrame, const SView& aView, SOffer* aOffer, const int aShow, const bool aIsOnTop, const ImVec2 aSize)
  {
    const float lScale = aFrame.mScale;
    const float lMargin = 14 * lScale;
    const float lFooter = std::round(FONT_SIZE * lScale * 1.9F);
    float lTop = lMargin;
    if (aOffer != nullptr && updateOffer(*aOffer, aView))
    {
      const float lHeight = std::round(FONT_SIZE * lScale * 2.6F);
      drawOffer(aFrame, *aOffer, aView.mSession.mNow, {lMargin, lTop}, {aSize.x - lMargin, lTop + lHeight});
      lTop += lHeight + lMargin;
    }
    // A plan without a 5-hour limit has no session window (buildView): the week alone, and no keys to choose.
    const bool lIsWeeklyOnly = aView.mSession.mState == EState::NoData && aView.mWeekly.mState != EState::NoData;
    const bool lHasSession = !lIsWeeklyOnly && aShow != 2;
    const bool lHasWeekly = lIsWeeklyOnly || aShow != 1;
    const float lPanels = lHasSession && lHasWeekly ? 2.0F : 1.0F;
    const float lHeight = (aSize.y - lTop - lMargin - lFooter - (lPanels - 1) * lMargin) / lPanels;
    if (lHasSession)
    {
      drawPanel(aFrame, "Session · 5-hour window", aView.mSession, {lMargin, lTop}, {aSize.x - lMargin, std::round(lTop + lHeight)});
      lTop = std::round(lTop + lHeight + lMargin);
    }
    if (lHasWeekly)
    {
      drawPanel(aFrame, "Weekly · 7-day window", aView.mWeekly, {lMargin, lTop}, {aSize.x - lMargin, std::round(lTop + lHeight)});
    }

    // Footer: the keys, the age of the newest reading and, where there is room, the version.
    const float lBaseline = aSize.y - lMargin - FONT_SIZE * lScale * 0.3F;
    const float lFont = 13.0F * lScale;
    float lX = lMargin + 4 * lScale;
    const std::array lKeys{std::pair{"1", "session"}, std::pair{"2", "weekly"}, std::pair{"3", "both"},
                           std::pair{"T", aIsOnTop ? "on top: on" : "on top: off"}, std::pair{"Esc", "quit"}};
    for (const auto& [lKey, lName] : std::span{lKeys}.subspan(lIsWeeklyOnly ? 3 : 0))
    {
      lX = text(aFrame, aFrame.mFonts.mBold, lFont, lX, lBaseline, aFrame.mColours.mText, lKey) + 5 * lScale;
      lX = text(aFrame, aFrame.mFonts.mRegular, lFont, lX, lBaseline, aFrame.mColours.mDimText, lName) + 16 * lScale;
    }
    const std::int64_t lNewest = std::max(aView.mSession.mNewestReading, aView.mWeekly.mNewestReading);
    const std::string lAge = lNewest == 0 ? "no readings yet" : "newest reading " + formatDuration(aView.mSession.mNow - lNewest) + " ago";
    const std::string lWithVersion = lAge + "  ·  cctrack " CCTRACK_VERSION;
    const float lRight = aSize.x - lMargin - 4 * lScale;
    const std::string& lStatus = lRight - textWidth(aFrame.mFonts.mRegular, lFont, lWithVersion) >= lX ? lWithVersion : lAge;
    text(aFrame, aFrame.mFonts.mRegular, lFont, lRight - textWidth(aFrame.mFonts.mRegular, lFont, lStatus), lBaseline, aFrame.mColours.mDimText, lStatus);
  }

  bool saveScreenshot(GLFWwindow* aWindow, const std::string& aFile)
  {
    int lWidth = 0;
    int lHeight = 0;
    glfwGetFramebufferSize(aWindow, &lWidth, &lHeight);
    std::vector<unsigned char> lPixels(static_cast<std::size_t>(lWidth) * static_cast<std::size_t>(lHeight) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, lWidth, lHeight, GL_RGB, GL_UNSIGNED_BYTE, lPixels.data());
    stbi_flip_vertically_on_write(1); // OpenGL reads the bottom row first
    return stbi_write_png(aFile.c_str(), lWidth, lHeight, 3, lPixels.data(), lWidth * 3) != 0;
  }

  /** The tray icon of the demos normal, limit and empty, one per row, at several sizes, each once
   * on a dark and once on a light background. */
  bool saveTrayShot(const std::string& aFile)
  {
    constexpr std::array SIZES{16, 20, 24, 32, 64};
    constexpr int PADDING = 8;
    constexpr int ROW = 64 + 2 * PADDING;
    constexpr std::array DEMOS{EDemo::Normal, EDemo::Limit, EDemo::Empty};
    constexpr std::array<std::array<int, 3>, 2> BACKGROUNDS{{{40, 40, 46}, {235, 235, 238}}};
    int lWidth = 0;
    for (const int lSize : SIZES)
    {
      lWidth += 2 * (lSize + 2 * PADDING);
    }
    const int lHeight = ROW * static_cast<int>(DEMOS.size());
    std::vector<unsigned char> lPixels(static_cast<std::size_t>(lWidth) * static_cast<std::size_t>(lHeight) * 3);
    for (std::size_t lRow = 0; lRow < DEMOS.size(); ++lRow)
    {
      const STrayIcon lIcon = trayIconOf(makeDemoView(DEMOS[lRow]));
      int lLeft = 0;
      for (const int lSize : SIZES)
      {
        const std::vector<std::uint8_t> lImage = drawTrayIcon(lSize, lIcon);
        for (const std::array<int, 3>& lBackground : BACKGROUNDS)
        {
          const int lCell = lSize + 2 * PADDING;
          for (int lY = 0; lY < ROW; ++lY)
          {
            for (int lX = 0; lX < lCell; ++lX)
            {
              const int lIconX = lX - PADDING;
              const int lIconY = lY - (ROW - lSize) / 2;
              const bool lIsIcon = lIconX >= 0 && lIconX < lSize && lIconY >= 0 && lIconY < lSize;
              const std::uint8_t* lInk = lIsIcon ? &lImage[static_cast<std::size_t>(lIconY * lSize + lIconX) * 4] : nullptr;
              const double lAlpha = lIsIcon ? lInk[3] / 255.0 : 0;
              unsigned char* lOut = &lPixels[(static_cast<std::size_t>(lRow) * ROW + static_cast<std::size_t>(lY)) * static_cast<std::size_t>(lWidth) * 3 +
                                             static_cast<std::size_t>(lLeft + lX) * 3];
              for (std::size_t lChannel = 0; lChannel < 3; ++lChannel)
              {
                const double lInkChannel = lIsIcon ? lInk[lChannel] : 0;
                lOut[lChannel] = static_cast<unsigned char>(std::lround(lInkChannel * lAlpha + lBackground[lChannel] * (1 - lAlpha)));
              }
            }
          }
          lLeft += lCell;
        }
      }
    }
    return stbi_write_png(aFile.c_str(), lWidth, lHeight, 3, lPixels.data(), lWidth * 3) != 0;
  }

  /** Draws a frame from GLFW's callbacks: while the window is resized, Windows and macOS run a loop of their own, in
   * which the frame loop of runWindow waits. */
  void drawFromCallback(GLFWwindow* aWindow)
  {
    (*static_cast<std::function<void()>*>(glfwGetWindowUserPointer(aWindow)))();
  }

  int runWindow(const SOptions& aOptions, const std::function<SView()>& aGetView, SOffer* aOffer)
  {
    glfwSetErrorCallback([](const int aError, const char* aDescription) { std::fprintf(stderr, "GLFW error %d: %s\n", aError, aDescription); });
#ifdef __APPLE__
    glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE); // relative paths stay those of the command line
#endif
    if (glfwInit() == GLFW_FALSE)
    {
      return 1;
    }
#ifdef __APPLE__
    // macOS has OpenGL 3 in a forward-compatible core profile only, which the GLSL 150 of the ImGui backend needs.
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#endif
    glfwWindowHint(GLFW_SAMPLES, 4);
    if (aOptions.mScreenshot)
    {
      // Drawn and saved, never shown: it must not take the focus from whatever the user does.
      glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
      glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
      // Windows clamps a framed window to the screen; a borderless one keeps the size asked for.
      glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
      glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    }
    else
    {
      glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE); // the size in logical pixels
      glfwWindowHint(GLFW_VISIBLE, aOptions.mIsInTray ? GLFW_FALSE : GLFW_TRUE);
    }
    GLFWwindow* lWindow = glfwCreateWindow(aOptions.mWidth, aOptions.mHeight, "cctrack", nullptr, nullptr);
    if (lWindow == nullptr)
    {
      glfwTerminate();
      return EXIT_NO_WINDOW;
    }
    glfwMakeContextCurrent(lWindow);
    glfwSwapInterval(1);
    glEnable(GL_MULTISAMPLE);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& lIo = ImGui::GetIO();
    lIo.IniFilename = nullptr;
    const SColours lColours;
    const SFonts lFonts = loadFonts();
    ImGui_ImplGlfw_InitForOpenGL(lWindow, true);
    ImGui_ImplOpenGL3_Init(nullptr);
    std::optional<CTray> lTray;
    if (!aOptions.mScreenshot)
    {
      lTray.emplace(lWindow, aOptions.mDemo.has_value());
      if (aOptions.mIsInTray && !lTray->hasIcon())
      {
        glfwShowWindow(lWindow); // no tray to bring it back from
      }
    }

    int lFrame = 0;
    float lAppliedScale = 0;
    int lShow = aOptions.mShow;
    bool lIsDrawing = false;
    // Draws a frame of aView into the back buffer.
    const auto lDraw = [&](const SView& aView) {
      lIsDrawing = true;
      // ImGui draws in window coordinates: pixels on Windows, points on macOS, where the framebuffer has the
      // pixels of the content scale already, and ImGui renders the fonts at its density.
      float lScale = aOptions.mScale.value_or(1.0F);
      if (!aOptions.mScale && !aOptions.mScreenshot)
      {
        int lWindowWidth = 0;
        int lPixelWidth = 0;
        glfwGetWindowSize(lWindow, &lWindowWidth, nullptr);
        glfwGetFramebufferSize(lWindow, &lPixelWidth, nullptr);
        glfwGetWindowContentScale(lWindow, &lScale, nullptr);
        lScale = lPixelWidth > 0 && lWindowWidth > 0 ? lScale * static_cast<float>(lWindowWidth) / static_cast<float>(lPixelWidth) : lScale;
      }
      if (lScale != lAppliedScale)
      {
        applyStyle(lScale, lColours);
        lAppliedScale = lScale;
      }

      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      for (int lKey = 1; lKey <= 3; ++lKey)
      {
        lShow = ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_0 + lKey), false) ? lKey : lShow;
      }
      bool lIsOnTop = glfwGetWindowAttrib(lWindow, GLFW_FLOATING) == GLFW_TRUE; // shared with the tray menu
      if (ImGui::IsKeyPressed(ImGuiKey_T, false))
      {
        lIsOnTop = !lIsOnTop;
        glfwSetWindowAttrib(lWindow, GLFW_FLOATING, lIsOnTop ? GLFW_TRUE : GLFW_FALSE);
      }
      if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false))
      {
        glfwSetWindowShouldClose(lWindow, GLFW_TRUE);
      }

      ImGui::SetNextWindowPos({0, 0});
      ImGui::SetNextWindowSize(lIo.DisplaySize);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
      ImGui::Begin("cctrack", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
      ImGui::PopStyleVar();
      // ImGui renders a font at the framebuffer density only while it is pushed: the bold one is drawn without.
      ImGui::PushFont(lFonts.mBold, FONT_SIZE);
      ImGui::PopFont();
      ImGui::PushFont(lFonts.mRegular, FONT_SIZE);
      drawWindow(SFrame{*ImGui::GetWindowDrawList(), lFonts, lScale, lColours}, aView, aOffer, lShow, lIsOnTop, lIo.DisplaySize);
      ImGui::PopFont();
      ImGui::End();
      ImGui::Render();

      int lWidth = 0;
      int lHeight = 0;
      glfwGetFramebufferSize(lWindow, &lWidth, &lHeight);
      glViewport(0, 0, lWidth, lHeight);
      const ImVec4 lBackground = ImGui::ColorConvertU32ToFloat4(lColours.mBackground);
      glClearColor(lBackground.x, lBackground.y, lBackground.z, 1);
      glClear(GL_COLOR_BUFFER_BIT);
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      lIsDrawing = false;
    };

    // While the window is resized, frames come from the callbacks instead of the loop, which would leave the window
    // stretched (macOS) or black (Windows) until the mouse button is released.
    std::function<void()> lDrawFromCallback = [&] {
      if (!lIsDrawing && glfwGetWindowAttrib(lWindow, GLFW_VISIBLE) == GLFW_TRUE)
      {
        lDraw(aGetView());
        glfwSwapBuffers(lWindow);
      }
    };
    if (!aOptions.mScreenshot)
    {
      glfwSetWindowUserPointer(lWindow, &lDrawFromCallback);
      glfwSetWindowRefreshCallback(lWindow, drawFromCallback);
      glfwSetFramebufferSizeCallback(lWindow, [](GLFWwindow* aWindow, int, int) { drawFromCallback(aWindow); });
    }

    int lExitStatus = 0;
    int lFramesLeft = 0;
    while (glfwWindowShouldClose(lWindow) == GLFW_FALSE)
    {
      if (aOptions.mScreenshot || lFramesLeft > 0)
      {
        glfwPollEvents();
      }
      else
      {
        glfwWaitEventsTimeout(IDLE_PERIOD);
        lFramesLeft = FRAMES_PER_EVENT;
      }
      --lFramesLeft;
      const SView lView = aGetView();
      if (lTray)
      {
        lTray->update(lView);
      }
      if (lTray && glfwGetWindowAttrib(lWindow, GLFW_VISIBLE) == GLFW_FALSE)
      {
        lFramesLeft = 0; // hidden in the tray: no frames, the icon refreshed once a second
        continue;
      }
      lDraw(lView);
      if (aOptions.mScreenshot && ++lFrame == SCREENSHOT_FRAME)
      {
        if (!saveScreenshot(lWindow, *aOptions.mScreenshot))
        {
          std::fprintf(stderr, "cannot write %s\n", aOptions.mScreenshot->c_str());
          lExitStatus = 1;
        }
        break;
      }
      glfwSwapBuffers(lWindow);
    }

    glfwSetWindowRefreshCallback(lWindow, nullptr);
    glfwSetFramebufferSizeCallback(lWindow, nullptr);
    lTray.reset();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(lWindow);
    glfwTerminate();
    return lExitStatus;
  }
}

int main(const int aArgumentCount, char** aArguments)
{
  const std::optional<SOptions> lOptions = parseArguments({aArguments, static_cast<std::size_t>(aArgumentCount)});
  if (!lOptions)
  {
    std::fputs(USAGE.data(), stderr);
    return 2;
  }
  if (lOptions->mTrayShot)
  {
    if (!saveTrayShot(*lOptions->mTrayShot))
    {
      std::fprintf(stderr, "cannot write %s\n", lOptions->mTrayShot->c_str());
      return 1;
    }
    return 0;
  }
  // One cctrack at a time: a second one shows the window of the first, unless it was to start in the tray.
  if (!lOptions->mDemo && !lOptions->mScreenshot && handOverToRunningInstance(!lOptions->mIsInTray))
  {
    return 0;
  }
  if (lOptions->mDemo)
  {
    const SView lView = makeDemoView(*lOptions->mDemo);
    return runWindow(*lOptions, [&lView] { return lView; }, nullptr);
  }

  // The view is asked for every frame: it is rebuilt at most once a second, and the readings read
  // again only when the database has changed, or has come to exist.
  CReadingLog lLog{dataDirectory()};
  std::vector<SReading> lReadings;
  std::int64_t lBuiltAt = -1;
  SView lView;
  SOffer lOffer;
  lOffer.mSettingsFile = claudeSettingsFile();
  lOffer.mLine = cctrackLineNextTo(programPath(aArguments[0]));
  return runWindow(*lOptions, [&] {
    const std::int64_t lNow =
        lOptions->mNow.value_or(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    if (lNow != lBuiltAt)
    {
      if (lLog.hasChanged())
      {
        lReadings = lLog.load(lNow - HISTORY_LENGTH);
      }
      lView = buildView(lReadings, lNow);
      lBuiltAt = lNow;
    }
    return lView;
  }, &lOffer);
}
