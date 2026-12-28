"""Everything a synth plug-in builds and has to pass."""

load(":plugin.bzl", "audio_plugin")

def synth_plugin(name, plugin_code, srcs, hdrs = [], deps = []):
    """Declares a synth, its bundles, and the checks every synth runs.

    Makes `<name>_vst3` for this machine, `<name>_macos` with both macOS bundles
    from any host, `<name>_processor` for the synth's own tests, and tests named
    `<name>_*_test`.

    Args:
      name: What hosts call it. Its code goes in a C++ namespace of this name in
        lower case.
      plugin_code: Four characters. Hosts find the plug-in in saved sessions by
        this, whatever its name: never change it.
      srcs: Its sources, with createPluginFilter() in one of them.
      hdrs: Headers its own tests can use.
      deps: C++ libraries.
    """
    audio_plugin(
        name = name,
        srcs = srcs,
        hdrs = hdrs,
        checks = "synth_checks.cc",
        is_synth = True,
        plugin_code = plugin_code,
        deps = deps,
    )
