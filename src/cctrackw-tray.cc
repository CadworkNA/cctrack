/** @file
 * Copyright (C) 2026 Cadwork Informatique Inc.
 *
 * The tray icon on Windows: Shell_NotifyIcon (version 4) with a hidden window of its own for its
 * messages, which the event loop of GLFW dispatches with all the others of the thread. Elsewhere
 * there is no tray and CTray does nothing.
 */

#include "cctrackw-tray.hh"

#ifdef _WIN32

#include "cctrackw-engine.hh"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <windowsx.h>

#include <GLFW/glfw3.h>

#include <string>

namespace cctrackw
{
  struct STrayNative
  {
    GLFWwindow* mWindow{nullptr};
    UINT mTaskbarCreated{0}; // sent when Explorer starts again, which forgets the icon
    UINT mShow{0};           // sent by a second cctrackw, which then leaves
    NOTIFYICONDATAW mData{}; // the icon as shown; its hWnd is the hidden window
    STrayIcon mIcon;         // in mData.hIcon
    std::string mTip;        // in mData.szTip
  };

  namespace
  {
    constexpr UINT CALLBACK_MESSAGE = WM_APP + 1;
    constexpr wchar_t CLASS_NAME[] = L"cctrackw-tray";
    constexpr wchar_t TITLE[] = L"cctrackw tray";           // of the hidden window; a second cctrackw looks for it
    constexpr wchar_t DEMO_TITLE[] = L"cctrackw tray demo"; // the demo is left alone
    constexpr wchar_t SHOW_MESSAGE[] = L"cctrackw-show";
    constexpr int MENU_SHOW = 1;
    constexpr int MENU_ON_TOP = 2;
    constexpr int MENU_QUIT = 3;

    bool isShown(GLFWwindow* aWindow)
    {
      return glfwGetWindowAttrib(aWindow, GLFW_VISIBLE) == GLFW_TRUE && glfwGetWindowAttrib(aWindow, GLFW_ICONIFIED) == GLFW_FALSE;
    }

    /** Shows, restores and raises the window (on a click of the user only). */
    void show(GLFWwindow* aWindow)
    {
      glfwShowWindow(aWindow);
      if (glfwGetWindowAttrib(aWindow, GLFW_ICONIFIED) == GLFW_TRUE)
      {
        glfwRestoreWindow(aWindow);
      }
      glfwFocusWindow(aWindow);
    }

    void showOrHide(GLFWwindow* aWindow)
    {
      if (isShown(aWindow))
      {
        glfwHideWindow(aWindow);
      }
      else
      {
        show(aWindow);
      }
    }

    /** The icon at the small icon size of the system, or null. */
    HICON createIcon(const STrayIcon& aIcon)
    {
      const int lSize = GetSystemMetrics(SM_CXSMICON);
      const std::vector<std::uint8_t> lPixels = drawTrayIcon(lSize, aIcon);
      BITMAPINFO lFormat{};
      lFormat.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      lFormat.bmiHeader.biWidth = lSize;
      lFormat.bmiHeader.biHeight = -lSize; // top row first
      lFormat.bmiHeader.biPlanes = 1;
      lFormat.bmiHeader.biBitCount = 32;
      lFormat.bmiHeader.biCompression = BI_RGB;
      void* lBits = nullptr;
      const HBITMAP lColour = CreateDIBSection(nullptr, &lFormat, DIB_RGB_COLORS, &lBits, nullptr, 0);
      const std::vector<std::uint8_t> lMaskBits(static_cast<std::size_t>((lSize + 15) / 16 * 2 * lSize), 0); // the alpha decides
      const HBITMAP lMask = CreateBitmap(lSize, lSize, 1, 1, lMaskBits.data());
      HICON lIcon = nullptr;
      if (lColour != nullptr && lMask != nullptr)
      {
        auto* lOut = static_cast<std::uint8_t*>(lBits);
        for (std::size_t lIndex = 0; lIndex < lPixels.size(); lIndex += 4) // RGBA to BGRA
        {
          lOut[lIndex] = lPixels[lIndex + 2];
          lOut[lIndex + 1] = lPixels[lIndex + 1];
          lOut[lIndex + 2] = lPixels[lIndex];
          lOut[lIndex + 3] = lPixels[lIndex + 3];
        }
        ICONINFO lInfo{TRUE, 0, 0, lMask, lColour};
        lIcon = CreateIconIndirect(&lInfo);
      }
      DeleteObject(lColour);
      DeleteObject(lMask);
      return lIcon;
    }

    /** Brings the icon and the tooltip in aNative.mData to aView; whether either changed. */
    bool refresh(STrayNative& aNative, const SView& aView)
    {
      bool lHasChanged = false;
      const STrayIcon lIcon = trayIconOf(aView);
      if (aNative.mData.hIcon == nullptr || lIcon != aNative.mIcon)
      {
        if (const HICON lNew = createIcon(lIcon); lNew != nullptr)
        {
          if (aNative.mData.hIcon != nullptr)
          {
            DestroyIcon(aNative.mData.hIcon); // the shell has a copy
          }
          aNative.mData.hIcon = lNew;
          aNative.mIcon = lIcon;
          lHasChanged = true;
        }
      }
      const std::string lTip = formatStatusLine(aView);
      if (lTip != aNative.mTip)
      {
        std::wstring lWide(lTip.size(), L'\0'); // never more UTF-16 units than UTF-8 bytes
        lWide.resize(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, lTip.data(), static_cast<int>(lTip.size()), lWide.data(),
                                                                  static_cast<int>(lWide.size()))));
        wcsncpy_s(aNative.mData.szTip, lWide.c_str(), _TRUNCATE);
        aNative.mTip = lTip;
        lHasChanged = true;
      }
      return lHasChanged;
    }

    void addIcon(STrayNative& aNative)
    {
      Shell_NotifyIconW(NIM_ADD, &aNative.mData);
      Shell_NotifyIconW(NIM_SETVERSION, &aNative.mData);
    }

    void showMenu(const STrayNative& aNative, const int aX, const int aY)
    {
      GLFWwindow* lWindow = aNative.mWindow;
      const bool lIsOnTop = glfwGetWindowAttrib(lWindow, GLFW_FLOATING) == GLFW_TRUE;
      const HMENU lMenu = CreatePopupMenu();
      AppendMenuW(lMenu, MF_STRING, MENU_SHOW, isShown(lWindow) ? L"Hide" : L"Show");
      AppendMenuW(lMenu, MF_STRING | (lIsOnTop ? MF_CHECKED : MF_UNCHECKED), MENU_ON_TOP, L"Always on top");
      AppendMenuW(lMenu, MF_SEPARATOR, 0, nullptr);
      AppendMenuW(lMenu, MF_STRING, MENU_QUIT, L"Quit");
      // As documented for notification icons, so that the menu closes when the user clicks elsewhere.
      SetForegroundWindow(aNative.mData.hWnd);
      const int lChoice = TrackPopupMenu(lMenu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, aX, aY, 0, aNative.mData.hWnd, nullptr);
      PostMessageW(aNative.mData.hWnd, WM_NULL, 0, 0);
      DestroyMenu(lMenu);
      if (lChoice == MENU_SHOW)
      {
        showOrHide(lWindow);
      }
      else if (lChoice == MENU_ON_TOP)
      {
        glfwSetWindowAttrib(lWindow, GLFW_FLOATING, lIsOnTop ? GLFW_FALSE : GLFW_TRUE);
      }
      else if (lChoice == MENU_QUIT)
      {
        glfwSetWindowShouldClose(lWindow, GLFW_TRUE);
      }
    }

    LRESULT CALLBACK windowProc(const HWND aWindow, const UINT aMessage, const WPARAM aWParam, const LPARAM aLParam)
    {
      auto* lNative = reinterpret_cast<STrayNative*>(GetWindowLongPtrW(aWindow, GWLP_USERDATA));
      if (lNative == nullptr)
      {
        return DefWindowProcW(aWindow, aMessage, aWParam, aLParam);
      }
      if (aMessage == CALLBACK_MESSAGE && LOWORD(aLParam) == NIN_SELECT)
      {
        showOrHide(lNative->mWindow);
      }
      else if (aMessage == CALLBACK_MESSAGE && LOWORD(aLParam) == WM_CONTEXTMENU)
      {
        showMenu(*lNative, GET_X_LPARAM(aWParam), GET_Y_LPARAM(aWParam));
      }
      else if (aMessage == lNative->mTaskbarCreated)
      {
        addIcon(*lNative);
      }
      else if (aMessage == lNative->mShow)
      {
        show(lNative->mWindow);
      }
      else if (aMessage == WM_CLOSE) // as "taskkill" sends it: quit, as the window does
      {
        glfwSetWindowShouldClose(lNative->mWindow, GLFW_TRUE);
      }
      else
      {
        return DefWindowProcW(aWindow, aMessage, aWParam, aLParam);
      }
      return 0;
    }
  }

  bool handOverToRunningInstance(const bool aIsToShow)
  {
    const HWND lRunning = FindWindowW(CLASS_NAME, TITLE);
    if (lRunning != nullptr && aIsToShow)
    {
      DWORD lProcess = 0;
      GetWindowThreadProcessId(lRunning, &lProcess);
      AllowSetForegroundWindow(lProcess); // the user started this one: that one may come to the front
      PostMessageW(lRunning, RegisterWindowMessageW(SHOW_MESSAGE), 0, 0);
    }
    return lRunning != nullptr;
  }

  CTray::CTray(GLFWwindow* aWindow, const bool aIsDemo)
  {
    const HINSTANCE lInstance = GetModuleHandleW(nullptr);
    WNDCLASSEXW lClass{};
    lClass.cbSize = sizeof(lClass);
    lClass.lpfnWndProc = windowProc;
    lClass.hInstance = lInstance;
    lClass.lpszClassName = CLASS_NAME;
    RegisterClassExW(&lClass);
    // A top-level window that is never shown, not a message-only one: those miss broadcasts such as TaskbarCreated.
    const HWND lHidden = CreateWindowExW(0, CLASS_NAME, aIsDemo ? DEMO_TITLE : TITLE, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, lInstance, nullptr);
    if (lHidden == nullptr)
    {
      return;
    }
    mNative = std::make_unique<STrayNative>();
    mNative->mWindow = aWindow;
    mNative->mTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    mNative->mShow = RegisterWindowMessageW(SHOW_MESSAGE);
    ChangeWindowMessageFilterEx(lHidden, mNative->mTaskbarCreated, MSGFLT_ALLOW, nullptr); // also when elevated
    NOTIFYICONDATAW& lData = mNative->mData;
    lData.cbSize = sizeof(lData);
    lData.hWnd = lHidden;
    lData.uID = 1;
    lData.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    lData.uCallbackMessage = CALLBACK_MESSAGE;
    lData.uVersion = NOTIFYICON_VERSION_4;
    refresh(*mNative, SView{});
    SetWindowLongPtrW(lHidden, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(mNative.get()));
    addIcon(*mNative);
  }

  CTray::~CTray()
  {
    if (mNative)
    {
      Shell_NotifyIconW(NIM_DELETE, &mNative->mData);
      DestroyWindow(mNative->mData.hWnd);
      if (mNative->mData.hIcon != nullptr)
      {
        DestroyIcon(mNative->mData.hIcon);
      }
    }
  }

  void CTray::update(const SView& aView)
  {
    if (!mNative)
    {
      return;
    }
    GLFWwindow* lWindow = mNative->mWindow;
    if (glfwGetWindowAttrib(lWindow, GLFW_VISIBLE) == GLFW_TRUE && glfwGetWindowAttrib(lWindow, GLFW_ICONIFIED) == GLFW_TRUE)
    {
      glfwHideWindow(lWindow); // minimised: out of the taskbar, into the tray
    }
    if (refresh(*mNative, aView))
    {
      Shell_NotifyIconW(NIM_MODIFY, &mNative->mData);
    }
  }
}

#else

namespace cctrackw
{
  struct STrayNative
  {
  };

  bool handOverToRunningInstance(bool)
  {
    return false;
  }

  CTray::CTray(GLFWwindow*, bool)
  {
  }

  CTray::~CTray() = default;

  void CTray::update(const SView&)
  {
  }
}

#endif
