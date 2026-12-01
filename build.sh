#!/usr/bin/env bash
# Configures and builds cctrack on macOS with CMake and Ninja (Xcode command line tools), optionally runs the tests,
# signs, notarises, packages and installs it.
#
#   --version X.Y.Z  stamped into both programs and the bundle (default 0.0.0)
#   --config Release|Debug  (default Release)
#   --universal      builds for arm64 and x86_64 in one bundle (the release does)
#   --test           runs the tests after the build
#   --no-build       skips configure, build and tests and uses build/cctrack.app as it is
#   --sign <identity>  signs cctrack-line and then the bundle with a Developer ID Application identity (a name or
#                    its SHA-1 from `security find-identity -v -p codesigning`), hardened runtime, secure timestamp
#   --notarize       (with --sign) has Apple notarise the bundle and staples the ticket to it; needs the App Store
#                    Connect API key in NOTARY_KEY (path of the .p8), NOTARY_KEY_ID and NOTARY_ISSUER
#   --package        zips cctrack.app, README.md, LICENSE and THIRD-PARTY-NOTICES.md as
#                    build/package/cctrack-<version>-macos.zip
#   --install        copies build/cctrack.app to /Applications/cctrack.app (replacing an older one) and makes its
#                    cctrack-line the status line command in Claude Code's settings.json
#   --sign, --notarize, --package and --install refuse a bundle whose version is not <version>.
#
#   ./build.sh --test
#   ./build.sh --test --install
#   ./build.sh --version 1.2.3 --universal --test --sign "Developer ID Application: …" --notarize --package
set -euo pipefail

config=Release
version=0.0.0
universal=false
test=false
build=true
identity=
notarize=false
package=false
install=false
while [[ $# -gt 0 ]]; do
  case "$1" in
    --version) version="${2:?--version needs X.Y.Z}"; shift 2 ;;
    --config) config="${2:?--config needs Release or Debug}"; shift 2 ;;
    --universal) universal=true; shift ;;
    --test) test=true; shift ;;
    --no-build) build=false; shift ;;
    --sign) identity="${2:?--sign needs an identity}"; shift 2 ;;
    --notarize) notarize=true; shift ;;
    --package) package=true; shift ;;
    --install) install=true; shift ;;
    *)
      echo "usage: $0 [--version X.Y.Z] [--config Release|Debug] [--universal] [--test] [--no-build]" \
        "[--sign <identity>] [--notarize] [--package] [--install]" >&2
      exit 2 ;;
  esac
done
fail() {
  echo "$*" >&2
  exit 2
}
[[ "$version" =~ ^(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})$ ]] || fail "--version must be X.Y.Z, got '$version'"
[[ "$config" == Release || "$config" == Debug ]] || fail "--config must be Release or Debug, got '$config'"
! $build && { $test || $universal; } && fail "--no-build skips the build and the tests; it does not take --test or --universal."
$notarize && [[ -z "$identity" ]] && fail "--notarize needs --sign: Apple notarises signed code only."

repo="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
buildPath="$repo/build"
app="$buildPath/cctrack.app"

if $build; then
  architectures=  # this machine's own, also after a universal build in the same directory
  $universal && architectures="arm64;x86_64"
  cmake -S "$repo" -B "$buildPath" -G Ninja -DCMAKE_BUILD_TYPE="$config" -DCCTRACK_VERSION="$version" \
    -DCMAKE_OSX_ARCHITECTURES="$architectures"
  cmake --build "$buildPath"
  if $test; then
    ctest --test-dir "$buildPath" --output-on-failure
  fi
fi

if [[ -n "$identity" ]] || $notarize || $package || $install; then
  [[ -d "$app" ]] || fail "$app is missing."
  found="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$app/Contents/Info.plist")"
  [[ "$found" == "$version" ]] || fail "$app has version '$found', not $version: build it with --version $version."
fi

if [[ -n "$identity" ]]; then
  # The helper first: signing the bundle seals what is in it, and notarisation wants every executable signed.
  for code in "$app/Contents/MacOS/cctrack-line" "$app"; do
    codesign --force --options runtime --timestamp --sign "$identity" "$code"
  done
  codesign --verify --deep --strict --verbose=2 "$app"
fi

if $notarize; then
  : "${NOTARY_KEY:?NOTARY_KEY must name the .p8 file of the App Store Connect API key}"
  : "${NOTARY_KEY_ID:?NOTARY_KEY_ID must be set}"
  : "${NOTARY_ISSUER:?NOTARY_ISSUER must be set}"
  submission="$buildPath/notarize/cctrack.zip"
  rm -rf "$buildPath/notarize"
  mkdir -p "$buildPath/notarize"
  ditto -c -k --keepParent "$app" "$submission"
  xcrun notarytool submit "$submission" --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" --wait \
    --output-format json | tee "$buildPath/notarize/result.json"
  status="$(plutil -extract status raw -o - "$buildPath/notarize/result.json")"
  if [[ "$status" != Accepted ]]; then
    id="$(plutil -extract id raw -o - "$buildPath/notarize/result.json")"
    xcrun notarytool log "$id" --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" >&2 || true
    echo "Notarisation ended with status '$status'." >&2
    exit 1
  fi
  xcrun stapler staple "$app"
  xcrun stapler validate "$app"
fi

if $package; then
  name="cctrack-$version-macos"
  packagePath="$buildPath/package"
  stage="$packagePath/$name"
  rm -rf "$packagePath"
  mkdir -p "$stage"
  ditto "$app" "$stage/cctrack.app"
  cp "$repo/README.md" "$repo/LICENSE" "$repo/THIRD-PARTY-NOTICES.md" "$stage/"
  # The files at the top of the zip, as in the Windows one; the bundle's signature and stapled ticket are files, not attributes.
  (cd "$stage" && ditto -c -k --norsrc . "../$name.zip")
  echo "$packagePath/$name.zip"
fi

if $install; then
  installed="/Applications/cctrack.app"
  if pgrep -qx -U "$(id -u)" cctrack; then
    echo "cctrack is running: quit it first, then install again." >&2
    exit 1
  fi
  if [[ ! -w /Applications ]]; then
    echo "/Applications is not writable for $(id -un): --install needs an administrator account." >&2
    exit 1
  fi
  rm -rf "$installed"
  ditto "$app" "$installed"
  "$installed/Contents/MacOS/cctrack-line" --install
  echo "Installed $installed; the status line command is $installed/Contents/MacOS/cctrack-line."
fi
