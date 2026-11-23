# cctrackw

cctrackw shows how much of your Claude Code subscription usage you have used, and where it is heading: the 5-hour
session window and the 7-day window, each with a chart of the usage so far and two projections.

It is two small programs for Windows:

- `cctrackw-line.exe` is the status line command of Claude Code. Claude Code passes it the current usage on every
  refresh; it records the reading and prints a one-line summary.
- `cctrackw.exe` is the window: gauges, charts and predictions from the recorded readings.

Nothing leaves your machine. cctrackw reads only what Claude Code passes to its status line command, has no network
code, and never reads your login.

## Install

Download `cctrackw-<version>-setup.exe` from the [releases page](https://github.com/CadworkNA/cctrackw/releases)
and run it. It installs for the current user only, without administrator rights, into
`%LOCALAPPDATA%\Programs\cctrackw`, adds cctrackw to the Start menu and, unless you untick it, starts it in the
notification area when you sign in. It does not change Claude Code's settings. A later version installs over it,
also while cctrackw and Claude Code are running: a running cctrackw is closed and started again in the notification
area.

`cctrackw-<version>-windows-x64.zip` holds the same two programs without a setup: unpack it where it will stay.
`SHA256SUMS` lists the hashes of both downloads. Everything is signed by Cadwork Informatique Inc. and needs nothing
else installed.

Then make `cctrackw-line.exe` the status line command in Claude Code's `settings.json` (`%USERPROFILE%\.claude`),
with its full path and forward slashes:

```json
{
  "statusLine": {
    "type": "command",
    "command": "C:/Users/you/AppData/Local/Programs/cctrackw/cctrackw-line.exe"
  }
}
```

Readings start with the next response in a Claude Code session. Claude Code sends usage only on subscription plans,
and not before a session's first response.

## The status line

```text
5h 45% · out 14:36 · 7d 71% · 87% at reset
```

Per window: the usage, then either when it runs out (`out 14:36`, for the week with the day) or the level it reaches
at the reset. At 100 % it shows when the window resets; `5h --` means the last window has ended and no new one has
started. Run by hand, `cctrackw-line.exe` prints the same line from the recorded readings.

## The window

Start `cctrackw.exe`. Each panel shows one usage window: the usage, when it resets, a chart over the whole window, and
two projections in words.

| Key | Action |
|---|---|
| `1` | session (5-hour window) only |
| `2` | weekly (7-day window) only |
| `3` | both |
| `T` | keep the window on top, or not |
| `Esc`, `Q` | quit |

While it runs, cctrackw has an icon in the notification area: a ring showing the session usage, red when the limit
is reached or the forecast runs out before the reset, with the status line as its tooltip. A click shows or hides the
window; the right button opens a menu (show or hide, always on top, quit). Minimising the window hides it there;
closing it quits. `cctrackw.exe --tray` starts hidden, for example from the Startup folder. Windows puts new icons in
the overflow area: drag it onto the taskbar to keep it in view. Only one cctrackw runs at a time: starting it again
shows the window of the one already running.

In the chart, solid is measured and dashed is projected: the amber area is the usage so far, the grey dashed line the
budget pace (even use over the whole window), the orange and cyan dashed lines the two projections. Hovering shows the
values at a time.

`cctrackw.exe --demo` shows generated data, to see what it looks like before any reading exists.

The footer shows the version and, in brackets, the commit it was built from; `cctrackw-line.exe --version` prints the
same.

## How the predictions work

Both are simple on purpose.

- **Window average:** the usage so far over the time since the window started. A window starts one length (5 hours or
  7 days) before its reset time with 0 % used, so one reading is enough.
- **Recent pace:** the rise over the last 30 minutes (session) or the last 24 hours (week).

A rate is never taken over less than 15 minutes (session) or 24 hours (week): early in a window, a short burst would
otherwise be projected as if it went on around the clock. Each projection ends either at the time usage reaches 100 %
or at the level reached at the reset. The status line and the red marker follow the recent pace while usage has risen
in the last 30 minutes, and the window average otherwise.

Usage only grows within a window, so a lower value from another, idle session is ignored. When the same session
reports at least 5 points less than before, the service has lowered the usage, and cctrackw follows it.

## Data

Readings are kept in an SQLite database, `%LOCALAPPDATA%\cctrackw\cctrackw.db`: per reading the time, the start of
the session id, the window, the percentage used and the reset time. Readings older than 90 days are deleted.
`CCTRACKW_DATA_DIR` moves the database elsewhere. Any SQLite tool can read it.

Version 0.1.0 kept the readings in `readings-YYYY-MM.csv` files there; they are imported into the database the first
time it is created, and then deleted. If the database is ever damaged, cctrackw shows no data: delete `cctrackw.db`
(and `cctrackw.db-wal`, `cctrackw.db-shm` if present) and it starts a new one.

## Limits

- cctrackw only knows what the status line passes on. While no Claude Code session is open there are no readings, and
  usage from other devices appears as a jump at the next reading.
- Limits that the status line does not carry, such as weekly limits for a single model, are not shown.

## Building

Visual Studio 2022 or later with the C++ tools, CMake and Ninja; PowerShell 7.

```powershell
.\build.ps1 -Test
```

builds `build\cctrackw.exe` and `build\cctrackw-line.exe` and runs the tests. The dependencies (GLFW, Dear ImGui,
JSON for Modern C++, SQLite, stb) are downloaded by CMake at pinned versions. `-Installer` also builds the setup program
(Inno Setup 6.4 or later), `-Package` the zip.

## Licence

MIT. Copyright (c) 2026 Cadwork Informatique Inc. See [LICENSE](LICENSE) and
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
