"""Everything a synth builds and has to pass."""

load(":plugin.bzl", "audio_plugin")

def synth_plugin(name, plugin_code, srcs, hdrs = [], deps = []):
    """Declares a plug-in that plays notes. See audio_plugin for the arguments."""
    audio_plugin(
        name = name,
        srcs = srcs,
        hdrs = hdrs,
        checks = ["plugin_checks.cc"],
        is_synth = True,
        plugin_code = plugin_code,
        deps = deps,
    )
