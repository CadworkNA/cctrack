# cctrack

[![Build](https://github.com/CadworkNA/cctrack/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/CadworkNA/cctrack/actions/workflows/build.yml?query=branch%3Amain)
[![CodeQL](https://github.com/CadworkNA/cctrack/actions/workflows/codeql.yml/badge.svg?branch=main)](https://github.com/CadworkNA/cctrack/actions/workflows/codeql.yml?query=branch%3Amain)
[![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/CadworkNA/cctrack/badge)](https://scorecard.dev/viewer/?uri=github.com/CadworkNA/cctrack)
[![Latest release](https://img.shields.io/github/v/release/CadworkNA/cctrack)](https://github.com/CadworkNA/cctrack/releases/latest)
[![Licence: MIT](https://img.shields.io/github/license/CadworkNA/cctrack)](LICENSE)

cctrack shows how much of your Claude Code subscription usage you have used, and where it is heading: the 5-hour
session window and the 7-day window, each with a chart of the usage so far and two projections.

<img src="docs/window.png" width="1100" alt="The cctrack window with the demo data: the session panel at 44 % running out at 10:14, 15 minutes before its reset, and the weekly panel at 63 %">

It is two small programs, for Windows (`.exe`) and macOS (in `cctrack.app`):

- `cctrack-line` is the status line command of Claude Code. Claude Code passes it the current usage on every
  refresh; it records the reading and prints a one-line summary.
- `cctrack` is the window: gauges, charts and predictions from the recorded readings.

Nothing leaves your machine. cctrack reads only what Claude Code passes to its status line command, has no network
code, and never reads your login.

cctrack is an independent program, not affiliated with or endorsed by Anthropic. Claude and Claude Code are
trademarks of Anthropic.

## Install

Download `cctrack-<version>-setup.exe` from the [releases page](https://github.com/CadworkNA/cctrack/releases)
and run it. It installs for the current user only, without administrator rights, into
`%LOCALAPPDATA%\Programs\cctrack` and adds cctrack to the Start menu. Unless you untick them, it starts cctrack in the
notification area when you sign in and makes `cctrack-line.exe` the status line command in Claude Code's
`settings.json`: a status line it replaces there is kept, and put back when cctrack is uninstalled. A later version
installs over it,
also while cctrack and Claude Code are running: a running cctrack is closed and started again in the notification
area.

`cctrack-<version>-windows-x64.zip` holds the same two programs without a setup: unpack it where it will stay.
`SHA256SUMS` lists the hashes of every download. The Windows programs and setup are signed by Cadwork Informatique
Inc. and need nothing else installed.

With the zip, `cctrack-line.exe --install` makes it the status line command in Claude Code's `settings.json`
(`%USERPROFILE%\.claude`, or `CLAUDE_CONFIG_DIR`) and `cctrack-line.exe --uninstall` undoes it. By hand, give its full
path with forward slashes:

```json
{
  "statusLine": {
    "type": "command",
    "command": "C:/Users/you/AppData/Local/Programs/cctrack/cctrack-line.exe"
  }
}
```

On macOS (13.3 or later, Apple silicon or Intel), install it with [Homebrew](https://brew.sh):

```sh
brew tap cadworkna/tap
brew install --cask cadworkna/tap/cctrack
```

This puts `cctrack.app` in `/Applications` and `cctrack-line` on the `PATH`; `brew upgrade --cask cctrack` updates it.
On an account without administrator rights, set `HOMEBREW_CASK_OPTS="--appdir=~/Applications"` in your shell profile
first.

Or download `cctrack-<version>-macos.zip`, unpack it and move `cctrack.app` to `/Applications`; to update, quit cctrack
and replace the app. Homebrew does not install over a copy from the zip: delete that one first. The app is signed
with the Developer ID of its author, Jean-Sebastien Paquet, and notarised by Apple.

Then start it: while its `cctrack-line` is not Claude Code's status line command, the window offers to make it so. Or,
from a terminal:

```sh
/Applications/cctrack.app/Contents/MacOS/cctrack-line --install
```

`--uninstall` undoes it; run it before `brew uninstall --cask cctrack` or deleting the app. An update keeps the status
line command. From a clone, `./build.sh --install` builds the app, copies it to `/Applications` and runs `--install`
(see [Building](#building)).

Readings start with the next response in a Claude Code session. Claude Code sends usage only on subscription plans,
and not before a session's first response.

## The status line

```text
5h 45% · out 14:36 · 7d 71% · 87% at reset
```

Per window: the usage, then either when it runs out (`out 14:36`, for the week with the day) or the level it reaches
at the reset. At 100 % it shows when the window resets; `5h --` means the last window has ended and no new one has
started. Run by hand, `cctrack-line` prints the same line from the recorded readings.

## The window

Start cctrack. While Claude Code's status line command is not `cctrack-line`, a banner at the top offers to make it so,
as `cctrack-line --install` does; closing it hides it until cctrack starts again. Each panel shows one usage window: the usage, when it resets, a chart over the whole window, and
two projections in words.

| Key | Action |
|---|---|
| `1` | session (5-hour window) only |
| `2` | weekly (7-day window) only |
| `3` | both |
| `T` | keep the window on top, or not |
| `Esc`, `Q` | quit |

On Windows, while it runs, cctrack has an icon in the notification area: a ring showing the session usage, red when the limit
is reached or the forecast runs out before the reset, with the status line as its tooltip. A click shows or hides the
window; the right button opens a menu (show or hide, always on top, quit). Minimising the window hides it there;
closing it quits. `cctrack.exe --tray` starts hidden, for example from the Startup folder. Windows puts new icons in
the overflow area: drag it onto the taskbar to keep it in view. Only one cctrack runs at a time: starting it again
shows the window of the one already running.

In the chart, solid is measured and dashed is projected: the amber area is the usage so far, the grey dashed line the
budget pace (even use over the whole window), the orange and cyan dashed lines the two projections. Hovering shows the
values at a time.

On macOS, cctrack is an ordinary app in the Dock, without an icon in the menu bar: closing the window or Cmd+Q quits
it, and minimising it puts it in the Dock.

On a plan without a 5-hour limit, Claude Code sends only the 7-day window: the window then shows the weekly panel
alone, and the status line only `7d`. After a change to such a plan, this starts with the first weekly reading that
comes without a 5-hour one; it ends with the next 5-hour reading.

<img src="docs/window-weekly.png" width="900" alt="The cctrack window with only the weekly panel, as on a plan without a 5-hour limit">

`cctrack --demo` shows generated data, to see what it looks like before any reading exists; the screenshots
here are of it (`--demo weekly` for the weekly panel alone).

The footer shows the version and, in brackets, the commit it was built from; `cctrack-line --version` prints the same.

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
reports at least 5 points less than before, the service has lowered the usage, and cctrack follows it.

## Data

Readings are kept in an SQLite database, `%LOCALAPPDATA%\cctrack\cctrack.db` (on macOS
`~/Library/Application Support/cctrack/cctrack.db`): per reading the time, the start of
the session id, the window, the percentage used and the reset time. Readings older than 90 days are deleted.
`CCTRACK_DATA_DIR` moves the database elsewhere. Any SQLite tool can read it.

Version 0.1.0 kept the readings in `readings-YYYY-MM.csv` files there; they are imported into the database the first
time it is created, and then deleted. If the database is ever damaged, cctrack shows no data: delete `cctrack.db`
(and `cctrack.db-wal`, `cctrack.db-shm` if present) and it starts a new one.

## Limits

- cctrack only knows what the status line passes on. While no Claude Code session is open there are no readings, and
  usage from other devices appears as a jump at the next reading.
- Limits that the status line does not carry, such as weekly limits for a single model, are not shown.

## Building

Visual Studio 2022 or later with the C++ tools, CMake and Ninja; PowerShell 7.

```powershell
.\build.ps1 -Test
```

builds `build\cctrack.exe` and `build\cctrack-line.exe` and runs the tests. The dependencies (GLFW, Dear ImGui,
JSON for Modern C++, SQLite, stb) are downloaded by CMake at pinned versions. `-Installer` also builds the setup program
(Inno Setup 6.4 or later), `-Package` the zip.

On macOS 13.3 or later: the Xcode command line tools, CMake and Ninja (`brew install cmake ninja`).

```sh
./build.sh --test
```

builds `build/cctrack.app`, with `cctrack-line` next to `cctrack` in `Contents/MacOS`, and runs the tests.
`--install` also copies it to `/Applications/cctrack.app` and sets the status line command (quit cctrack first).
`--universal` builds for Apple silicon and Intel; `--sign`, `--notarize` and `--package` make the release zip (see
the top of `build.sh`).

## Contributing and security

Bug reports and pull requests are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md). To report a vulnerability, see
[SECURITY.md](SECURITY.md).

## Licence

MIT. Copyright (c) 2026 Cadwork Informatique Inc. See [LICENSE](LICENSE) and
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
