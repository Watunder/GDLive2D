#!/usr/bin/env bash
#
# Sync the built plugin into a test Godot project (GDExtension).
#
#   Usage: test/setup_addons.sh [project]
#
# Requires: bash, git and a built addons/gdlive2d.

set -e

cd "$(git rev-parse --show-toplevel)"

ADDONS_SRC="addons/gdlive2d"
PROJECT="${1:-smoke}"
ADDONS_DST="test/$PROJECT/addons/gdlive2d"

if [ ! -d "$ADDONS_SRC" ]; then
	echo "error: $ADDONS_SRC not found" >&2
	exit 1
fi
if [ ! -f "test/$PROJECT/project.godot" ]; then
	echo "error: test/$PROJECT is not a Godot project" >&2
	exit 1
fi

rm -rf "$ADDONS_DST"
mkdir -p "$ADDONS_DST"
cp -R "$ADDONS_SRC/." "$ADDONS_DST/"
echo "installed $ADDONS_SRC -> $ADDONS_DST"
