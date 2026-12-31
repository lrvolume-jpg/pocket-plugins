#!/bin/bash
# Copies the finished Pocket plugins to where Logic looks for them.
cd "$(dirname "$0")" || exit 1
DEST="$HOME/Library/Audio/Plug-Ins/Components"
finish() { echo; read -r -p "Press Return to close. "; exit "$1"; }

IFS=. read -r MAJOR MINOR _ <<< "$(sw_vers -productVersion).0"
if [ "$MAJOR" -lt 10 ] || { [ "$MAJOR" -eq 10 ] && [ "$MINOR" -lt 15 ]; }; then
  echo "This Mac runs macOS $(sw_vers -productVersion). The plugins need 10.15 (Catalina) or newer."; finish 1
fi
mkdir -p "$DEST"
for P in PocketTune PocketMix PocketDouble PocketAdlib PocketMaster; do
  if [ ! -d "Plugins/$P.component" ]; then echo "$P is missing. Unzip the download again."; finish 1; fi
  ditto "Plugins/$P.component" "$DEST/$P.component" || { echo "$P could not be copied."; finish 1; }
  # These plugins aren't registered with Apple, so clear the download mark on these five only.
  xattr -dr com.apple.quarantine "$DEST/$P.component" 2>/dev/null
  echo "$P installed."
done
killall -9 AudioComponentRegistrar >/dev/null 2>&1
echo; echo "Done. Quit and reopen Logic, then look in Audio FX > Audio Units > Pocket Audio."
finish 0
