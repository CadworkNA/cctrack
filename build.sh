#!/usr/bin/env bash
# Configures and builds cctrack on macOS with CMake and Ninja (Xcode command line tools), optionally runs the tests
# and installs it.
#
#   --version X.Y.Z  stamped into both programs and the bundle (default 0.0.0)
#   --config Release|Debug  (default Release)
#   --test           runs the tests after the build
#   --install        copies build/cctrack.app to ~/Applications/cctrack.app (for the current user, replacing an
#                    older one) and makes its cctrack-line the status line command in Claude Code's settings.json
#
#   ./build.sh --test
#   ./build.sh --test --install
set -euo pipefail

config=Release
version=0.0.0
test=false
install=false
while [[ $# -gt 0 ]]; do
  case "$1" in
    --version) version="${2:?--version needs X.Y.Z}"; shift 2 ;;
    --config) config="${2:?--config needs Release or Debug}"; shift 2 ;;
    --test) test=true; shift ;;
    --install) install=true; shift ;;
    *) echo "usage: $0 [--version X.Y.Z] [--config Release|Debug] [--test] [--install]" >&2; exit 2 ;;
  esac
done
if [[ ! "$version" =~ ^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})$ ]]; then
  echo "--version must be X.Y.Z, got '$version'" >&2
  exit 2
fi
if [[ "$config" != Release && "$config" != Debug ]]; then
  echo "--config must be Release or Debug, got '$config'" >&2
  exit 2
fi

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
build="$repo/build"

cmake -S "$repo" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE="$config" -DCCTRACK_VERSION="$version"
cmake --build "$build"
if $test; then
  ctest --test-dir "$build" --output-on-failure
fi

if $install; then
  app="$HOME/Applications/cctrack.app"
  if pgrep -qx -U "$(id -u)" cctrack; then
    echo "cctrack is running: quit it first, then install again." >&2
    exit 1
  fi
  mkdir -p "$HOME/Applications"
  rm -rf "$app"
  ditto "$build/cctrack.app" "$app"
  "$app/Contents/MacOS/cctrack-line" --install
  echo "Installed $app; the status line command is $app/Contents/MacOS/cctrack-line."
fi
