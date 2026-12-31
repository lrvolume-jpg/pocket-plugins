#!/bin/bash
# Builds the five Pocket plugins on this Mac and installs them for Logic Pro.
set -euo pipefail
cd "$(dirname "$0")"

say_step() { printf '\n==> %s\n' "$1"; }
trap 'printf "\nSomething went wrong. Copy the last lines above and send them to Claude.\n"' ERR

if [ "$(uname)" != "Darwin" ]; then
  echo "This installer needs a Mac."; exit 1
fi

VERSION="$(sw_vers -productVersion)"
IFS=. read -r MAJOR MINOR PATCH <<< "$VERSION.0.0"
PATCH="${PATCH%%.*}"
if [ "$MAJOR" -ge 11 ]; then
  TARGET="$MAJOR.0"
elif [ "$MAJOR" -eq 10 ] && [ "$MINOR" -eq 15 ] && [ "$PATCH" -ge 4 ]; then
  TARGET="10.15"
else
  echo "This Mac runs macOS $VERSION. The plugins need macOS 10.15.4 (Catalina) or newer."
  echo "Most Macs from 2012 can be updated to Catalina for free. Check that your other music software works on it first."
  exit 1
fi

if ! xcode-select -p >/dev/null 2>&1 || ! xcrun --find clang >/dev/null 2>&1; then
  echo "Your Mac needs Apple's free Command Line Tools first."
  echo "Click Install in the window that opens, wait until it finishes, then run this again."
  xcode-select --install || true
  exit 0
fi

# Build outside Downloads or iCloud folders, which can add tags that break signing.
WORK="$HOME/Library/Caches/PocketVocals-build"
mkdir -p "$WORK"

if command -v cmake >/dev/null 2>&1 && cmake -E capabilities | grep -Eq '"major":(4|3,"minor":(2[2-9]|[3-9][0-9]))'; then
  CMAKE="$(command -v cmake)"
else
  say_step "Getting the build tool (CMake)"
  xcrun python3 -m venv "$WORK/tools"
  "$WORK/tools/bin/python" -m pip install --quiet --upgrade pip
  "$WORK/tools/bin/python" -m pip install --quiet "cmake>=3.22"
  CMAKE="$WORK/tools/bin/cmake"
fi

say_step "Downloading the plugin framework (JUCE)"
"$CMAKE" -S . -B "$WORK/build" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET="$TARGET"

DEST="$HOME/Library/Audio/Plug-Ins/Components"
N=0
for P in PocketTune PocketMix PocketDouble PocketAdlib PocketMaster; do
  N=$((N + 1))
  say_step "Building $P ($N of 5). This can take a few minutes."
  "$CMAKE" --build "$WORK/build" --target "${P}_AU" -j "$(sysctl -n hw.ncpu)"
  if [ ! -d "$DEST/$P.component" ]; then
    echo "The build finished but $P was not found in $DEST"; exit 1
  fi
done

say_step "Checking them with Apple's Audio Unit test"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
sleep 2
FAILED=0
for PAIR in PocketTune:Ptun PocketMix:Pmix PocketDouble:Pdbl PocketAdlib:Padl PocketMaster:Pmst; do
  P="${PAIR%%:*}"
  if auval -v aufx "${PAIR##*:}" Pokt > "$WORK/$P-check.txt" 2>&1; then
    echo "$P passed."
  else
    tail -20 "$WORK/$P-check.txt"
    echo "$P did not pass, so Logic may refuse it. Send the lines above to Claude."
    FAILED=1
  fi
done
[ "$FAILED" = 0 ] || exit 1

printf '\nDone. Quit and reopen Logic Pro, then look under Audio FX > Audio Units > Pocket Audio.\n'
