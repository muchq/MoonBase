"""Everything a plug-in builds and has to pass."""

load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")
load("@rules_juce//juce:defs.bzl", "juce_binary_data", "juce_plugin")
load("@rules_pkg//pkg:tar.bzl", "pkg_tar")
load(":app.bzl", "synth_app")
load(":macos.bzl", "macos_bundles")

_UI = "//domains/media/libs/audio/ui:"
_TESTING = "//domains/media/libs/audio/testing:"

# When only shared code changes, a few plug-ins run these under the sanitizers for
# all of them: see drop_repeated_checks in scripts/sanitize-needed-lib.sh.
_REPEATED = ["every-plugin"]

def audio_plugin(name, plugin_code, srcs, kind, hdrs = [], deps = [], version = None):
    """Declares a plug-in, its bundles, and the checks it runs.

    Use synth_plugin, effect_plugin or modulator_plugin. It needs a CHANGELOG.md, which its About shows, and
    with a version, a docs/poster.jpg and docs/poster.json: see docs/RELEASE.md.

    Makes `<name>_vst3` for this machine, `<name>_macos` with the macOS bundles
    from any host, with a version `<name>_linux` as Linux players download it, for a synth
    its app (see app.bzl), `<name>_processor` for the plug-in's own tests, and tests named
    `<name>_*_test`.

    Args:
      name: What hosts call it. Its code goes in a C++ namespace of this name in
        lower case.
      plugin_code: Four characters. Hosts find the plug-in in saved sessions by
        this, whatever its name: never change it.
      srcs: Its sources, with createPluginFilter() in one of them.
      kind: "synth" for one that plays notes, "effect" for one that works on a sound that
        comes in, or "modulator" for one that notes play but that makes no sound: it sends
        MIDI, and what the checks listen to is the first channel after its silent pair.
      hdrs: Headers its own tests can use.
      deps: C++ libraries.
      version: Three numbers. Declaring one releases it: see docs/RELEASE.md. The rest are
        0.0.1, which is never released.
    """
    if version == "0.0.1":
        fail("0.0.1 is what a plug-in that isn't released says. Declare a higher version.")
    if kind not in ["synth", "effect", "modulator"]:
        fail("No kind of plug-in is a " + kind)
    is_synth = kind == "synth"
    plays_notes = kind != "effect"
    released = version != None
    version = version or "0.0.1"
    namespace = name.lower()
    changes = name + "Changes"
    juce_binary_data(
        name = changes,
        srcs = ["CHANGELOG.md"],
    )
    cc_library(
        name = name + "_product",
        srcs = [_UI + "product.cc"],
        copts = ["-fvisibility=hidden"],
        linkstatic = True,
        local_defines = [
            "PRODUCT_CHANGES=" + changes,
            'PRODUCT_CHANGES_HEADER=\\"%s/%s.h\\"' % (native.package_name(), changes),
            'PRODUCT_VERSION=\\"%s\\"' % version,
        ],
        deps = [
            ":" + changes,
            _UI + "product",
        ],
    )
    juce_plugin(
        name = name,
        srcs = srcs,
        hdrs = hdrs,
        bundle_id = "com.muchq." + namespace,
        is_synth = plays_notes,
        manufacturer = "MuchQ",
        manufacturer_code = "MchQ",
        midi_input = plays_notes,
        midi_output = kind == "modulator",
        plugin_code = plugin_code,
        version = version,
        deps = deps + [":%s_product" % name],
    )

    # Cross-compiled, so that a build of //... on Linux covers them.
    macos_bundles(
        name = name + "_macos",
        srcs = [
            ":%s_au" % name,
            ":%s_vst3" % name,
        ] + ([":%s_app" % name] if is_synth else []),
        minimum_os = "26.0",
    )
    if is_synth:
        synth_app(
            name = name,
            bundle_id = "com.muchq.%s.app" % namespace,
            released = released,
            version = version,
        )

    # The channel that says whether it is playing.
    heard = "2" if kind == "modulator" else "0"

    cc_test(
        name = name + "_checks_test",
        size = "small",
        timeout = "long",  # Under a sanitizer.
        srcs = [
            _TESTING + "editor_checks.cc",
            _TESTING + "state_checks.cc",
        ] + {
            "effect": [_TESTING + "effect_checks.cc"],
            "modulator": [],
            "synth": [_TESTING + "plugin_checks.cc"],
        }[kind],
        # Away from any presets of the person running it.
        env = {"HOME": "/nonexistent"},
        linkstatic = True,
        tags = _REPEATED,
        deps = [
            ":%s_processor" % name,
            _TESTING + "plugin",
            "//domains/media/libs/audio/ui",
            "@googletest//:gtest_main",
        ],
    )

    if is_synth:
        cc_test(
            name = name + "_randomize_test",
            size = "small",
            timeout = "long",  # Under a sanitizer.
            srcs = [_TESTING + "randomize_checks.cc"],
            env = {"HOME": "/nonexistent"},
            linkstatic = True,
            # Hundreds of sounds, each played through.
            shard_count = 6,
            tags = _REPEATED,
            deps = [
                ":%s_processor" % name,
                _TESTING + "plugin",
                "@googletest//:gtest_main",
            ],
        )

    cc_test(
        name = name + "_realtime_test",
        size = "small",
        srcs = [_TESTING + "realtime_checks.cc"],
        env = {
            "HEARD": heard,
            "HOME": "/nonexistent",
        },
        # Counts allocations, including those JUCE makes without operator new.
        linkopts = [
            "-Wl,--wrap=malloc",
            "-Wl,--wrap=calloc",
            "-Wl,--wrap=realloc",
        ],
        linkstatic = True,
        tags = _REPEATED,
        target_compatible_with = ["@platforms//os:linux"],
        deps = [
            _TESTING + "allocations",
            _TESTING + "play_head",
            ":%s_processor" % name,
            "@googletest//:gtest_main",
        ],
    )

    cc_test(
        name = name + "_bundle_test",
        size = "small",
        srcs = [_TESTING + "bundle_checks.cc"],
        data = [":%s_vst3" % name],
        env = {
            "BUNDLE": "$(rootpath :%s_vst3)" % name,
            "PRODUCT": name,
        },
        linkopts = ["-ldl"],
        # A plug-in links with -z defs, and only an executable carries the
        # sanitizer runtime. The other tests sanitize the same code.
        tags = ["no-sanitize"],
        target_compatible_with = [
            "@platforms//cpu:x86_64",
            "@platforms//os:linux",
        ],
        deps = ["@googletest//:gtest_main"],
    )

    cc_test(
        name = name + "_host_test",
        size = "small",
        srcs = [_TESTING + "host_checks.cc"],
        data = [":%s_vst3" % name],
        env = {
            "BUNDLE": "$(rootpath :%s_vst3)" % name,
            "HEARD": heard,
            "HOME": "/nonexistent",
            "IS_SYNTH": str(int(plays_notes)),
            "PRODUCT": name,
        },
        linkstatic = True,
        tags = ["no-sanitize"],  # As above.
        target_compatible_with = [
            "@platforms//cpu:x86_64",
            "@platforms//os:linux",
        ],
        deps = [
            "//domains/media/libs/engine:loader",
            _TESTING + "allocations",
            "@googletest//:gtest_main",
        ],
    )

    if released:
        pkg_tar(
            name = name + "_linux",
            srcs = [":%s_vst3" % name],
            extension = "tar.gz",
            mode = "0644",
            package_file_name = "%s-%s-linux-x86_64.tar.gz" % (name, version),
            target_compatible_with = [
                "@platforms//cpu:x86_64",
                "@platforms//os:linux",
            ],
        )

        cc_test(
            name = name + "_poster_test",
            size = "small",
            timeout = "moderate",  # Under a sanitizer.
            srcs = [_TESTING + "poster_checks.cc"],
            data = native.glob(["docs/poster.*"], allow_empty = True),
            env = {
                "DOCS": native.package_name() + "/docs",
                "HOME": "/nonexistent",
            },
            linkstatic = True,
            tags = _REPEATED,
            deps = [
                ":%s_processor" % name,
                _TESTING + "plugin",
                _TESTING + "poster_checks",
                "//domains/media/libs/audio/ui",
                "@googletest//:gtest_main",
            ],
        )

    native.genquery(
        name = name + "_bundled",
        testonly = True,
        expression = "deps(%s)" % native.package_relative_label(":%s_processor" % name),
        opts = [
            "--noimplicit_deps",
            "--notool_deps",
        ],
        scope = [":%s_processor" % name],
    )

    cc_test(
        name = name + "_about_test",
        size = "small",
        srcs = [_TESTING + "about_checks.cc"],
        data = [
            ":%s_bundled" % name,
            ":%s_macos" % name,
        ],
        env = {
            "BUNDLED": "$(rootpath :%s_bundled)" % name,
            "BUNDLES": "$(rootpaths :%s_macos)" % name,
        },
        linkstatic = True,
        tags = ["no-sanitize"],  # As below.
        deps = [
            ":%s_processor" % name,
            _UI + "product",
            "@googletest//:gtest_main",
        ],
    )

    cc_test(
        name = name + "_macos_test",
        size = "small",
        srcs = [_TESTING + "macos_checks.cc"],
        data = [":%s_macos" % name],
        env = {
            "BUNDLES": "$(rootpaths :%s_macos)" % name,
            "APP_ID": "com.muchq.%s.app" % namespace,
            "COUNT": "3" if is_synth else "2",
            # As it is in a mangled name.
            "NAMESPACE": "%d%s" % (len(namespace), namespace),
            "PRODUCT": name,
            "VERSION": version,
        },
        # The bundles would be sanitized too, and a plug-in cannot link that way.
        tags = ["no-sanitize"],
        deps = ["@googletest//:gtest_main"],
    )
