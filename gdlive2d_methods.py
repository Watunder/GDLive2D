import os


def _get_library(dir, *paths):
    return os.path.join(dir, *paths)


def get_arch(platform, arch):
    if arch == "x86_32":
        return "x86"
    if platform == "android" and arch == "arm64":
        return "arm64-v8a"
    return arch


def link_static_cubism_core_library(env, dir):
    platform = env["platform"]
    arch = get_arch(platform, env["arch"])

    if platform == "windows":
        if env.get("use_mingw", False):
            raise ValueError("The static Cubism Core library is not supported for MinGW.")

        crt = "MDd" if env["debug_crt"] else "MT" if env["use_static_cpp"] else "MD"
        lib = _get_library(
            dir,
            platform,
            arch,
            env["MSVC_VERSION"].replace(".", ""),
            f"Live2DCubismCore_{crt}.lib",
        )
    elif platform == "linux":
        lib = _get_library(dir, platform, arch, "libLive2DCubismCore.a")
    elif platform == "macos":
        lib = _get_library(dir, platform, arch, "libLive2DCubismCore.a")
    elif platform == "ios":
        target = "Release" if env["target"] == "template_release" else "Debug"
        if env["ios_simulator"]:
            sdk = f"{target}-iphonesimulator-{env['arch']}"
        else:
            sdk = f"{target}-iphoneos"
        lib = _get_library(dir, platform, sdk, "libLive2DCubismCore.a")
    elif platform == "android":
        lib = _get_library(dir, platform, arch, "libLive2DCubismCore.a")
        # csmiPlatformDependentLogPrint invokes __android_log_print
        env.Append(LIBS=["log"])
    else:
        raise ValueError("The Cubism SDK does not ship a static Cubism Core library for: " + platform)

    env.Append(LIBS=[env.File(lib)])


def link_shared_cubism_core_library(env, dir):
    platform = env["platform"]
    arch = get_arch(platform, env["arch"])

    if platform == "windows":
        lib = _get_library(dir, platform, arch, "Live2DCubismCore.lib")
        if not env.get("use_mingw", False):
            # LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32
            env.Append(LINKFLAGS=["/DEPENDENTLOADFLAG:0x900"])
    elif platform == "linux":
        lib = _get_library(dir, platform, arch, "libLive2DCubismCore.so")
        env.Append(LINKFLAGS=["-Wl,-R,'$$ORIGIN'"])
    elif platform == "macos":
        lib = _get_library(dir, platform, "libLive2DCubismCore.dylib")
        env.Append(LINKFLAGS=["-Wl,-rpath,@loader_path"])
    elif platform == "android":
        lib = _get_library(dir, platform, arch, "libLive2DCubismCore.so")
        if arch != "x86":
            # https://developer.android.com/guide/practices/page-sizes#compile-16-kb-alignment
            env.Append(LINKFLAGS=["-Wl,-z,max-page-size=16384", "-Wl,-z,common-page-size=16384"])
    else:
        raise ValueError("The Cubism SDK does not ship a shared Cubism Core library for: " + platform)

    env.Append(LIBS=[env.File(lib)])

    if platform == "windows":
        return _get_library(dir, platform, arch, "Live2DCubismCore.dll")
    else:
        return lib


def create_gdextension_config(plugin_name, static_cubism_core):
    from config import SUPPORTED_PLATFORM_ARCHS

    # Library file extension per platform.
    library_extensions = {
        "windows": "dll",
        "linux": "so",
        "macos": "dylib",
        "android": "so",
    }

    supported_platforms = list(SUPPORTED_PLATFORM_ARCHS)
    if not static_cubism_core:
        # The Cubism SDK does not ship a shared Cubism Core library for ios.
        supported_platforms.remove("ios")

    lines = [
        "[configuration]",
        "",
        # Must match the entry symbol exported by register_types.cpp.
        'entry_symbol="gdlive2d_init"',
        'compatibility_minimum="4.5"',
        "",
        "[libraries]",
        "",
    ]

    for platform in supported_platforms:
        targets = {"template_debug": "debug", "template_release": "release"}
        # Only desktop platforms provide an editor library.
        if platform not in ("android", "ios"):
            targets = {"editor": "editor", **targets}
        # An xcframework holds every architecture in a single directory.
        if platform == "ios":
            arch_suffixes = [""]
            extension = "xcframework"
        else:
            arch_suffixes = [f".{arch}" for arch in sorted(SUPPORTED_PLATFORM_ARCHS[platform])]
            extension = library_extensions[platform]
        for arch_suffix in arch_suffixes:
            lines.extend(
                f'{platform}.{build_type}{arch_suffix}="bin/lib{plugin_name}.{platform}.'
                f'{target}{arch_suffix}.{extension}"'
                for target, build_type in targets.items()
            )

    if not static_cubism_core:
        lines.extend(["", "[dependencies]", ""])
        for platform in supported_platforms:
            if platform == "windows":
                library = "Live2DCubismCore.dll"
            else:
                library = f"libLive2DCubismCore.{library_extensions[platform]}"
            # Android packages the dependency once per ABI.
            if platform == "android":
                tags = [f"{platform}.{arch}" for arch in sorted(SUPPORTED_PLATFORM_ARCHS[platform])]
            else:
                tags = [platform]
            for tag in tags:
                lines.extend([f"{tag}={{", f'"bin/{library}": ""', "}"])

    return "\n".join(lines) + "\n"
