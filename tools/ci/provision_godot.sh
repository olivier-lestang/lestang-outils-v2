#!/bin/bash
# Lot 652: the house band answers with the pinned Godot. The
# script VERIFIES, it never installs: the SDKs of the band
# walked by hand ( tools/ci/godot-pin.json carries the pin )
# and an agent that carries the wrong Godot refuses honestly.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
pin="$here/godot-pin.json"
version_string="$(sed -n 's/.*"version_string": *"\([^"]*\)".*/\1/p' "$pin")"
templates_sha="$(sed -n 's/.*"sha256_export_templates": *"\([^"]*\)".*/\1/p' "$pin")"
templates_name="Godot_v4.7.2-stable_export_templates.tpz"

case "$(uname)" in
  Linux)
    binary="/usr/local/bin/godot-4.7.2"
    templates="$HOME/.local/share/godot/export_templates/4.7.2.stable/$templates_name"
    ;;
  Darwin)
    binary="$HOME/tools/godot-4.7.2/Godot.app/Contents/MacOS/Godot"
    templates="$HOME/Library/Application Support/Godot/export_templates/4.7.2.stable/$templates_name"
    ;;
  *)
    echo "the Godot of the house does not know this Unix: $(uname)" >&2
    exit 1
    ;;
esac

if [ ! -x "$binary" ]; then
  echo "the pinned Godot binary is missing on this agent: $binary" >&2
  exit 1
fi
got="$("$binary" --version)"
if [ "$got" != "$version_string" ]; then
  echo "the Godot of this agent answers $got, the pin is $version_string" >&2
  exit 1
fi
if [ ! -f "$templates" ]; then
  echo "the export templates of the pin are missing on this agent: $templates" >&2
  exit 1
fi
if command -v sha256sum >/dev/null 2>&1; then
  got="$(sha256sum "$templates" | cut -d' ' -f1)"
else
  got="$(shasum -a 256 "$templates" | cut -d' ' -f1)"
fi
if [ "$got" != "$templates_sha" ]; then
  echo "the export templates of this agent answer the wrong sha256, the pin is $templates_sha" >&2
  exit 1
fi
echo "the house band answers with the pinned Godot $version_string"
