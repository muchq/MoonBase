"""A synth on its own, with no DAW, and what it has to pass."""

load("@rules_cc//cc:defs.bzl", "cc_test")
load("@rules_juce//juce:defs.bzl", "juce_app")
load("@rules_pkg//pkg:mappings.bzl", "pkg_attributes", "pkg_files")
load("@rules_pkg//pkg:tar.bzl", "pkg_tar")

_APP = "//domains/media/libs/audio/app"
_TESTING = "//domains/media/libs/audio/testing:"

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
    juce_app(
        name = name,
        srcs = [_APP + ":main.cc"],
        bundle_id = bundle_id,
        icon = "docs/icon.icns",
        # No reason to use the microphone, as nothing here opens an input.
        info = {
            "LSApplicationCategoryType": "public.app-category.music",
            "LSMinimumSystemVersion": "26.0",
        },
        version = version,
        deps = [
            ":%s_processor" % name,
            _APP,
            "//domains/media/libs/audio/ui:product",
        ],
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
            _APP + ":icon",
            _TESTING + "app",
            _TESTING + "contrast",
            _TESTING + "icon_checks",
            _TESTING + "repaints",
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
