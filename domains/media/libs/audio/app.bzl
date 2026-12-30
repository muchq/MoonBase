"""A synth on its own, with no DAW, and what it has to pass."""

load("@rules_cc//cc:defs.bzl", "cc_binary", "cc_test")
load("@rules_pkg//pkg:mappings.bzl", "pkg_attributes", "pkg_files")
load("@rules_pkg//pkg:tar.bzl", "pkg_tar")

_APP = "//domains/media/libs/audio/app"
_TESTING = "//domains/media/libs/audio/testing:"

# No reason to use the microphone, as nothing here opens an input.
_PLIST = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key><string>{name}</string>
    <key>CFBundleIconFile</key><string>icon</string>
    <key>CFBundleIdentifier</key><string>{identifier}</string>
    <key>CFBundleName</key><string>{name}</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>{version}</string>
    <key>CFBundleVersion</key><string>{version}</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.music</string>
    <key>LSMinimumSystemVersion</key><string>26.0</string>
    <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
"""

def _macos_app_impl(ctx):
    name = ctx.attr.product
    out = ctx.actions.declare_directory(name + ".app")
    plist = ctx.actions.declare_file(ctx.label.name + ".plist")
    ctx.actions.write(plist, _PLIST.format(
        identifier = ctx.attr.bundle_id,
        name = name,
        version = ctx.attr.version,
    ))
    ctx.actions.run_shell(
        arguments = [out.path, name, ctx.file.binary.path, plist.path, ctx.file.icon.path],
        command = """
            mkdir -p "$1/Contents/MacOS" "$1/Contents/Resources" &&
            cp "$3" "$1/Contents/MacOS/$2" && chmod 755 "$1/Contents/MacOS/$2" &&
            cp "$4" "$1/Contents/Info.plist" && cp "$5" "$1/Contents/Resources/icon.icns"
        """,
        inputs = [ctx.file.binary, ctx.file.icon, plist],
        mnemonic = "MacosApp",
        outputs = [out],
    )
    return [DefaultInfo(files = depset([out]))]

_macos_app = rule(
    implementation = _macos_app_impl,
    attrs = {
        "binary": attr.label(allow_single_file = True, mandatory = True),
        "bundle_id": attr.string(mandatory = True),
        "icon": attr.label(allow_single_file = [".icns"], mandatory = True),
        "product": attr.string(mandatory = True),
        "version": attr.string(mandatory = True),
    },
)

def synth_app(name, bundle_id, version, released):
    """Declares the app of a synth. audio_plugin calls it.

    It needs a docs/icon.icns, which `<name>_app_test` makes.

    Makes `<name>` for this machine, `<name>_app` as a macOS bundle, and once released
    `<name>_app_linux` as Linux players download it.

    Args:
      name: The synth's. Its processor is `<name>_processor`.
      bundle_id: Not its plug-in's.
      version: Three numbers.
      released: Whether that is one that players get.
    """
    cc_binary(
        name = name,
        srcs = [_APP + ":main.cc"],
        copts = ["-fvisibility=hidden"],
        # ALSA is the player's own, and may be newer than what this links with.
        linkopts = select({
            "@platforms//os:linux": [
                "-Wl,--strip-debug",
                "-Wl,--allow-shlib-undefined",
            ],
            "//conditions:default": [],
        }),
        linkstatic = True,
        stamp = 0,
        target_compatible_with = select({
            "@platforms//os:linux": ["@platforms//cpu:x86_64"],
            "@platforms//os:macos": [],
            "//conditions:default": ["@platforms//:incompatible"],
        }),
        deps = [
            ":%s_processor" % name,
            _APP,
            "//domains/media/libs/audio/ui:product",
            "@rules_juce//juce:app",
        ],
    )
    _macos_app(
        name = name + "_app",
        binary = ":" + name,
        bundle_id = bundle_id,
        icon = "docs/icon.icns",
        product = name,
        target_compatible_with = ["@platforms//os:macos"],
        version = version,
    )

    cc_test(
        name = name + "_app_test",
        size = "small",
        timeout = "long",  # Under a sanitizer.
        srcs = [_TESTING + "app_checks.cc"],
        data = native.glob(["docs/icon.icns"], allow_empty = True),
        env = {
            "HOME": "/nonexistent",
            "ICON": native.package_name() + "/docs/icon.icns",
        },
        linkopts = select({
            "@platforms//os:linux": ["-Wl,--allow-shlib-undefined"],
            "//conditions:default": [],
        }),
        linkstatic = True,
        tags = ["every-plugin"],  # As in plugin.bzl.
        deps = [
            ":%s_processor" % name,
            _APP,
            _TESTING + "app",
            _TESTING + "contrast",
            "//domains/media/libs/audio/ui",
            "@googletest//:gtest_main",
        ],
    )

    if released:
        pkg_files(
            name = name + "_executable",
            srcs = [":" + name],
            attributes = pkg_attributes(mode = "0755"),
        )
        pkg_tar(
            name = name + "_app_linux",
            srcs = [":%s_executable" % name],
            extension = "tar.gz",
            package_file_name = "%s-%s-app-linux-x86_64.tar.gz" % (name, version),
            target_compatible_with = [
                "@platforms//cpu:x86_64",
                "@platforms//os:linux",
            ],
        )
