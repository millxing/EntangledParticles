#!/usr/bin/env python3
"""Makes factory presets from the user presets that you saved in Rack.

    tools/factory_presets.py            copies new and changed presets into the folder presets
    tools/factory_presets.py --check    only shows what the command would do

Save a preset in Rack with a right-click on the module: Preset > Save as. Rack puts the file in
its user folder, in presets/EntangledParticles/<module slug>/. This tool copies each file to
presets/<module slug>/ of the plugin and removes the look settings (panel theme, display color,
spectrum view) and the voice settings of the Onde modules, so that a factory preset changes only the sound. It does not change or delete
the files in the Rack user folder. Run `make test-menus` after it: that test loads each preset.
"""
import json
import pathlib
import sys

LOOK = ("darkPanel", "color", "spectrum", "voiceAssignment", "followPitch", "showFirstVoice")
REPO = pathlib.Path(__file__).resolve().parent.parent
USER = pathlib.Path.home() / "Library/Application Support/Rack2/presets/EntangledParticles"


def clean(text):
    preset = json.loads(text)
    for key in LOOK:
        preset.get("data", {}).pop(key, None)
    return json.dumps(preset, indent=2) + "\n"


def main():
    check = "--check" in sys.argv[1:]
    slugs = {m["slug"] for m in json.loads((REPO / "plugin.json").read_text())["modules"]}
    # The presets that are in the plugin already must also have no look settings.
    sources = sorted((REPO / "presets").glob("*/*.vcvm")) + sorted(USER.glob("*/*.vcvm"))
    changed = 0
    for source in sources:
        slug = source.parent.name
        if slug not in slugs:
            sys.exit(f"{source}: no module has the slug {slug}")
        target = REPO / "presets" / slug / source.name
        text = clean(source.read_text())
        if target.exists() and target.read_text() == text:
            continue
        changed += 1
        print(("would write " if check else "wrote ") + str(target.relative_to(REPO)))
        if not check:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(text)
    print(f"{changed} of {len(sources)} files " + ("need a change" if check else "changed"))


if __name__ == "__main__":
    main()
