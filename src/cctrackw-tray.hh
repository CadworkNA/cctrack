/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The tray icon of the window: a ring gauge of the session window, with the status line as its
 * tooltip. The image is portable and lives in the core library (cctrackw-tray-icon.cc); the icon
 * itself exists on Windows only (cctrackw-tray.cc), and elsewhere CTray does nothing.
 */

#pragma once

#include "cctrackw-view.hh"

#include <cstdint>
#include <memory>
#include <vector>

struct GLFWwindow;

namespace cctrackw
{
  enum class ETrayState
  {
    Normal, // amber
    Alert,  // red: at the limit, or running out before the reset
    NoData  // the grey track only
  };

  /** What the icon shows. */
  struct STrayIcon
  {
    int mPercent{0}; // rounded, 0 to 100
    ETrayState mState{ETrayState::NoData};

    bool operator==(const STrayIcon&) const = default;
  };

  /** The icon of the session window of aView. */
  STrayIcon trayIconOf(const SView& aView);

  /** The ring gauge of aIcon, aSize x aSize RGBA pixels, top row first, alpha not premultiplied. */
  std::vector<std::uint8_t> drawTrayIcon(int aSize, const STrayIcon& aIcon);

  /** Whether a cctrackw with a tray icon is already running; if so and aIsToShow, it is asked to show
   * its window. The demo is not counted and never asked. */
  bool handOverToRunningInstance(bool aIsToShow);

  struct STrayNative; // the Windows side, in the .cc

  /** The tray icon of aWindow: a click shows or hides the window, the right button opens a menu,
   * and minimising the window hides it in the tray. */
  class CTray
  {
  public:
    CTray(GLFWwindow* aWindow, bool aIsDemo);
    ~CTray();
    CTray(const CTray&) = delete;
    CTray& operator=(const CTray&) = delete;

    /** Whether there is a tray icon to bring a hidden window back with. */
    bool hasIcon() const
    {
      return mNative != nullptr;
    }

    /** Shows aView in the icon and the tooltip where they changed; hides the window if it was minimised. */
    void update(const SView& aView);

  private:
    std::unique_ptr<STrayNative> mNative; // none without a tray
  };
}
