import os


def _get_library(core_dir, *paths):
    return os.path.join(core_dir, "lib", *paths)


def link_cubism_core_library(env, core_dir):
    if env["platform"] == "windows":
        if env.get("use_mingw", False):
            raise ValueError("The Cubism Core library linking is not supported for MinGW.")

        arch = env["arch"]
        if arch == "x86_32":
            arch = "x86"
        rt = "MDd" if env["debug_crt"] else "MT" if env["use_static_cpp"] else "MD"
        lib = _get_library(
            core_dir,
            "windows",
            arch,
            env["MSVC_VERSION"].replace(".", ""),
            "Live2DCubismCore_{}.lib".format(rt),
        )
    elif env["platform"] == "ios":
        target = "Release" if env["target"] == "template_release" else "Debug"
        if env["ios_simulator"]:
            sdk = f"{target}-iphonesimulator-{env['arch']}"
        else:
            sdk = f"{target}-iphoneos"
        lib = _get_library(core_dir, env["platform"], sdk, "libLive2DCubismCore.a")
    elif env["platform"] == "android":
        arch = env["arch"]
        if arch == "x86_32":
            arch = "x86"
        elif arch == "arm64":
            arch = "arm64-v8a"
        # elif arch == "arm32":
        #     arch = "armeabi-v7a"
        lib = _get_library(core_dir, env["platform"], arch, "libLive2DCubismCore.a")
        # Link liblog as the SDK's Android samples do.
        env.Append(LIBS=["log"])
    elif env["platform"] in ("linux", "macos"):
        lib = _get_library(core_dir, env["platform"], env["arch"], "libLive2DCubismCore.a")
    else:
        raise ValueError("The Cubism Core library linking is not implemented for platform: " + env["platform"])

    env.Append(LIBS=[env.File(lib)])
