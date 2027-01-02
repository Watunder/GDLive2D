#!/usr/bin/env python

import glob
import os

from config import can_build, get_opts
from gdlive2d_methods import (
    create_gdextension_config,
    link_shared_cubism_core_library,
    link_static_cubism_core_library,
)

PLUGIN_NAME = "gdlive2d"
ADDON_DIR = os.path.join("addons", PLUGIN_NAME)

CUBISM_FRAMEWORK_SRC_PATHS = (
    ".",
    "Effect",
    "Id",
    "Math",
    "Model",
    # "Motion",
    "Physics",
    "Rendering",
    "Type",
    "Utils",
)

CUBISM_FRAMEWORK_EXCLUDE_FILES = (
    "CubismCdiJson.cpp",
    "CubismViewMatrix.cpp",
    "CubismUserModel.cpp",
    # "CubismRenderer.cpp",
)

# Make godot-cpp scons happy
custom_arguments = {}
for opt in get_opts():
    key = opt[0]
    if key in ARGUMENTS:
        custom_arguments[key] = ARGUMENTS.pop(key)

env = SConscript("lib/godot-cpp/SConstruct").Clone()

ARGUMENTS.update(custom_arguments)
opts = Variables([], ARGUMENTS)
for opt in get_opts():
    opts.Add(opt)
opts.Update(env)

if not can_build(env, env["platform"]):
    exit(255)

thirdparty_cubism_core_dir = os.path.join(env["cubism_sdk"], "Core")
thirdparty_cubism_framework_src_dir = os.path.join(env["cubism_sdk"], "Framework", "src")

env.Prepend(CPPPATH=[os.path.join(thirdparty_cubism_core_dir, "include")])
env.Prepend(CPPPATH=[thirdparty_cubism_framework_src_dir])

# Thirdparty source files

sources = []

thirdparty_cubism_framework_sources = [
    file
    for path in CUBISM_FRAMEWORK_SRC_PATHS
    for file in glob.glob(os.path.join(thirdparty_cubism_framework_src_dir, path, "*.cpp"))
    if os.path.basename(file) not in CUBISM_FRAMEWORK_EXCLUDE_FILES
]

sources += thirdparty_cubism_framework_sources

if env["static_cubism_core"]:
    link_static_cubism_core_library(env, os.path.join(thirdparty_cubism_core_dir, "lib"))
else:
    runtime = link_shared_cubism_core_library(env, os.path.join(thirdparty_cubism_core_dir, "dll"))
    Default(env.Install(os.path.join(ADDON_DIR, "bin"), runtime))

Default(
    env.Textfile(
        os.path.join(ADDON_DIR, "live2d.gdextension"),
        env.Value(create_gdextension_config(PLUGIN_NAME, env["static_cubism_core"])),
        TEXTFILESUFFIX="",
    )
)

# Godot source files

sources += glob.glob("*.cpp")
sources += glob.glob("src/*.cpp")
sources += glob.glob("src/utils/*.cpp")
sources += glob.glob("src/editor/*.cpp")
sources += glob.glob("src/rendering/*.cpp")

BIN_DIR = env.Dir("#bin").abspath
OBJ_DIR = os.path.join(BIN_DIR, "obj")

BIN_NAME = "lib{}{}{}".format(PLUGIN_NAME, env["suffix"], env["SHLIBSUFFIX"])


def _resolve_object_target(env, src, obj_dir):
    root_abs = env.Dir("#").abspath
    src_abs = env.File(src).abspath
    src_rel = os.path.normpath(os.path.relpath(src_abs, root_abs))
    src_rel_stem = os.path.splitext(src_rel)[0]
    return os.path.join(root_abs, obj_dir, src_rel_stem)


library = env.SharedLibrary(
    os.path.join(BIN_DIR, BIN_NAME),
    source=[env.SharedObject(_resolve_object_target(env, s, OBJ_DIR), s) for s in sources],
)

installed_library = env.InstallAs(
    os.path.join(ADDON_DIR, "bin", BIN_NAME),
    next(n for n in library if os.path.basename(n.get_abspath()) == BIN_NAME),
)

env.NoCache(library)
Default(installed_library)
