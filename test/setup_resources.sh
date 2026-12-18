#!/usr/bin/env bash
#
# Sync the Cubism SDK sample models into a test Godot project.
#
#   Usage: test/setup_resources.sh [project] [resources]
#
# Requires: bash, git and the Cubism SDK sample resources.

set -e

cd "$(git rev-parse --show-toplevel)"

PROJECT="${1:-smoke}"
RESOURCES_DST="test/$PROJECT/resources"

RESOURCES_SRC="${2:-}"
if [ -z "$RESOURCES_SRC" ]; then
	for dir in lib/CubismSdkForNative-*/Samples/Resources; do
		RESOURCES_SRC="$dir"
		break
	done
fi

if [ ! -f "test/$PROJECT/project.godot" ]; then
	echo "error: test/$PROJECT is not a Godot project" >&2
	exit 1
fi
if [ ! -d "$RESOURCES_SRC" ]; then
	echo "error: Cubism SDK sample resources not found" >&2
	exit 1
fi

rm -rf "$RESOURCES_DST"
mkdir -p "$RESOURCES_DST"
cp -R "$RESOURCES_SRC/." "$RESOURCES_DST/"
echo "installed $RESOURCES_SRC -> $RESOURCES_DST"
