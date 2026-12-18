#!/bin/sh
# Builds a release of the GoStream controller firmware, and the copy on the project site that the
# update page's "Download and install" button uses.
#
#   tools/make-release.sh
#
# The version comes from GSCTL_VERSION in platformio.ini. Writes:
#   release/<version>/   the files for the GitHub release (git-ignored)
#   docs/firmware/       latest.json and the update file, served by GitHub Pages (committed)
# Then commit docs/firmware, push, and publish release/<version>/* with `gh release create`.
set -eu
cd "$(dirname "$0")/.."

PIO=${PIO:-pio}
command -v "$PIO" >/dev/null 2>&1 || PIO=~/ClaudeCode/glucocube/.venv/bin/pio
PY=$(dirname "$(command -v "$PIO")")/python
[ -x "$PY" ] || PY=python3
ESPTOOL=~/.platformio/packages/tool-esptoolpy/esptool.py
BOOT_APP0=~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin

V=$(sed -n 's/.*GSCTL_VERSION=\\"\([^\\]*\)\\".*/\1/p' platformio.ini | head -1)
[ -n "$V" ] || { echo "no GSCTL_VERSION in platformio.ini" >&2; exit 1; }
echo "GoStream controller $V"

"$PIO" run -e fnk0104n
B=.pio/build/fnk0104n

OUT=release/$V
rm -rf "$OUT"
mkdir -p "$OUT"
cp "$B/firmware.bin" "$OUT/gostream-controller-$V-update.bin"
"$PY" "$ESPTOOL" --chip esp32s3 merge_bin -o "$OUT/gostream-controller-$V.bin" \
    --flash_mode keep --flash_freq keep --flash_size keep \
    0x0 "$B/bootloader.bin" 0x8000 "$B/partitions.bin" \
    0xe000 "$BOOT_APP0" 0x10000 "$B/firmware.bin" >/dev/null
(cd "$OUT" && shasum -a 256 ./*.bin | sed 's| \./| |' > SHA256SUMS.txt)

# The project site keeps only the newest update file.
FW=docs/firmware
rm -rf "$FW"
mkdir -p "$FW"
cp "$OUT/gostream-controller-$V-update.bin" "$FW/"
"$PY" - "$V" "$FW" <<'PY'
import hashlib, json, pathlib, sys
v, fw = sys.argv[1], pathlib.Path(sys.argv[2])
name = f"gostream-controller-{v}-update.bin"
data = (fw / name).read_bytes()
latest = {"version": v,
          "update": {"file": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}}
(fw / "latest.json").write_text(json.dumps(latest, indent=2) + "\n")
PY

echo
ls -l "$OUT" "$FW"
echo
echo "Next: commit docs/firmware (and the version bump), push, then:"
echo "  gh release create v$V --title \"GoStream controller $V\" --notes-file <notes.md> --latest $OUT/*"
