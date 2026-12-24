#!/usr/bin/env bash
#
# Create a new test Godot project with a read-only project.godot.
#
#   Usage: test/new_project.sh <project>
#
# Requires: bash and git.

set -e

cd "$(git rev-parse --show-toplevel)"

NAME="${1:-}"
PROJECT_DIR="test/$NAME"

if [ -z "$NAME" ]; then
	echo "Usage: test/new_project.sh <project>" >&2
	exit 1
fi
case "$NAME" in
*[!a-z0-9_-]*)
	echo "Error: project name may only contain a-z, 0-9, _ and -" >&2
	exit 1
	;;
esac
if [ -e "$PROJECT_DIR" ]; then
	echo "Error: $PROJECT_DIR already exists" >&2
	exit 1
fi

TITLE="$(printf '%s' "${NAME:0:1}" | tr '[:lower:]' '[:upper:]')${NAME:1}"

mkdir -p "$PROJECT_DIR"

cat > "$PROJECT_DIR/project.godot" << EOF
; Engine configuration file.
; It's best edited using the editor UI and not directly,
; since the parameters that go here are not all obvious.
;
; Format:
;   [section] ; section goes between []
;   param=value ; assign values to parameters

config_version=5

[application]

config/name="GDLive2D $TITLE Test"
run/main_scene="res://$NAME.tscn"
config/features=PackedStringArray("4.5", "GL Compatibility")

[display]

window/size/viewport_width=1600
window/size/viewport_height=1600
window/stretch/mode="canvas_items"

[rendering]

renderer/rendering_method="gl_compatibility"
renderer/rendering_method.mobile="gl_compatibility"
EOF

cat > "$PROJECT_DIR/$NAME.tscn" << EOF
[gd_scene format=3]

[ext_resource type="Script" path="res://$NAME.gd" id="1"]

[node name="$TITLE" type="Node2D"]
script = ExtResource("1")
EOF

cat > "$PROJECT_DIR/$NAME.gd" << EOF
extends Node2D
EOF

chmod 444 "$PROJECT_DIR/project.godot"
echo "Created $PROJECT_DIR (project.godot is read-only)"
