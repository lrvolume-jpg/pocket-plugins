#!/bin/bash
# Copies the finished FIREBALL plugins to where Logic looks for them.
cd "$(dirname "$0")" || exit 1
DEST="$HOME/Library/Audio/Plug-Ins/Components"
finish() { echo; read -r -p "Press Return to close. "; exit "$1"; }

IFS=. read -r MAJOR MINOR _ <<< "$(sw_vers -productVersion).0"
if [ "$MAJOR" -lt 10 ] || { [ "$MAJOR" -eq 10 ] && [ "$MINOR" -lt 15 ]; }; then
  echo "This Mac runs macOS $(sw_vers -productVersion). The plugins need 10.15 (Catalina) or newer."; finish 1
fi
mkdir -p "$DEST"
for P in Tune EQ DeEss Comp Mix Double Adlib Delay Verb Master; do
  C="Fireball$P.component"
  if [ ! -d "Plugins/$C" ]; then echo "Fireball $P is missing. Unzip the download again."; finish 1; fi
  ditto "Plugins/$C" "$DEST/$C" || { echo "Fireball $P could not be copied. Is the disk full?"; finish 1; }
  # These plugins aren't registered with Apple, so clear the download mark on these only.
  xattr -dr com.apple.quarantine "$DEST/$C" 2>/dev/null
  echo "Fireball $P installed."
done
killall -9 AudioComponentRegistrar >/dev/null 2>&1
echo; echo "Done. Quit and reopen Logic, then look in Audio FX > Audio Units > FIREBALL."
finish 0
