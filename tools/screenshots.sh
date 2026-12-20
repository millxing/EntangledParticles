#!/bin/zsh
# Makes the module pictures of the manual: docs/screenshots/*.png
#
#   tools/screenshots.sh
#
# The panel pictures use the module defaults. A second capture shows the Cyan display option.
# The script does not change your Rack folder and does not change the normal build:
#   1. It copies the source to a temporary folder and builds it there with -DEP_SCREENSHOTS
#      (see src/plugin.cpp).
#   2. It starts Rack in screenshot mode with a temporary user folder. No window opens.
#   3. tools/compose_screenshots.py copies the pictures to docs/screenshots and makes the
#      picture with all modules.
#
# Necessary: the Rack SDK (see the Makefile), VCV Rack 2, and Python 3 with Pillow.
# The picture docs/screenshots/LoupeZoom.png is not made here: it needs a Rack window
# (see LOUPE_SELFTEST in src/Loupe.cpp).
set -e

REPO=${0:A:h:h}
RACK_APP=${RACK_APP:-$HOME/Applications/VCV Rack 2 Pro.app}
[[ -d $RACK_APP ]] || RACK_APP="/Applications/VCV Rack 2 Pro.app"
[[ -d $RACK_APP ]] || RACK_APP="/Applications/VCV Rack 2 Free.app"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/src"
rsync -a --exclude build --exclude dist --exclude .git --exclude plugin.dylib --exclude docs "$REPO/" "$WORK/src/"
(cd "$WORK/src" && CXXFLAGS=-DEP_SCREENSHOTS make dist > "$WORK/build.log" 2>&1) || { tail -30 "$WORK/build.log"; exit 1; }

mkdir -p "$WORK/user/plugins-mac-arm64"
cp -R "$WORK/src/dist/EntangledParticles" "$WORK/user/plugins-mac-arm64/"
# Rack requires a manifest entry for each screenshot-only model.
python3 - "$WORK/user/plugins-mac-arm64/EntangledParticles/plugin.json" <<'PY'
import json, sys
path = sys.argv[1]
manifest = json.load(open(path))
# Render the legacy panel for the older patch instructions, too.
for module in manifest["modules"]:
    if module["slug"] == "SplineLab":
        module.pop("hidden", None)
for slug in ("QuantizzWithConvert", "SquishLight"):
    manifest["modules"].append({"slug": slug, "name": slug, "description": "", "tags": []})
json.dump(manifest, open(path, "w"), indent=2)
PY
echo '{"autoCheckUpdates": false, "showTipsOnLaunch": false}' > "$WORK/user/settings.json"

"$RACK_APP/Contents/MacOS/Rack" -u "$WORK/user" -t 2 > "$WORK/rack.log" 2>&1 || { tail -30 "$WORK/user/log.txt"; exit 1; }

mv "$WORK/user/screenshots/EntangledParticles" "$WORK/default-panels"
EP_SCREENSHOT_CYAN=1 "$RACK_APP/Contents/MacOS/Rack" -u "$WORK/user" -t 2 > "$WORK/rack-cyan.log" 2>&1 || { tail -30 "$WORK/user/log.txt"; exit 1; }

python3 "$REPO/tools/compose_screenshots.py" "$WORK/default-panels" "$WORK/user/screenshots/EntangledParticles" "$REPO/docs/screenshots"

# Songz with the notes of the lanes on its display (the box NOTES) and the own clock.
# Rack does not make a picture again if its file is there.
rm -rf "$WORK/user/screenshots"
EP_SCREENSHOT_NOTES=1 "$RACK_APP/Contents/MacOS/Rack" -u "$WORK/user" -t 2 > "$WORK/rack-notes.log" 2>&1 || { tail -30 "$WORK/user/log.txt"; exit 1; }
cp "$WORK/user/screenshots/EntangledParticles/Songz.png" "$REPO/docs/screenshots/SongzNotes.png"
