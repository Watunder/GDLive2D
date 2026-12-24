#!/usr/bin/env bash
#
# Sync the built plugin into a test Godot project (GDExtension).
#
#   Usage: test/setup_addons.sh <project>
#
# Requires: bash, git and a built addons/gdlive2d.

set -e

cd "$(git rev-parse --show-toplevel)"

ADDONS_SRC="addons/gdlive2d"
PROJECT="${1:-}"
ADDONS_DST="test/$PROJECT/addons/gdlive2d"

if [ -z "$PROJECT" ]; then
	echo "Usage: test/setup_addons.sh <project>" >&2
	echo "Available projects:" >&2
	for path in test/*/project.godot; do
		if [ -f "$path" ]; then
			echo "  $(basename "$(dirname "$path")")" >&2
		fi
	done
	exit 1
fi

if [ ! -d "$ADDONS_SRC" ]; then
	echo "Error: $ADDONS_SRC not found" >&2
	exit 1
fi
if [ ! -f "test/$PROJECT/project.godot" ]; then
	echo "Error: test/$PROJECT is not a Godot project" >&2
	exit 1
fi

rm -rf "$ADDONS_DST"
mkdir -p "$ADDONS_DST"
cp -R "$ADDONS_SRC/." "$ADDONS_DST/"
echo "Installed $ADDONS_SRC -> $ADDONS_DST"
