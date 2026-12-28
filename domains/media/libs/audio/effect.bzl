"""Everything an effect builds and has to pass."""

load(":plugin.bzl", "audio_plugin")

def effect_plugin(name, plugin_code, srcs, hdrs = [], deps = []):
    """Declares a plug-in that works on sound. See audio_plugin for the arguments."""
    audio_plugin(
        name = name,
        srcs = srcs,
        hdrs = hdrs,
        checks = ["effect_checks.cc"],
        is_synth = False,
        plugin_code = plugin_code,
        deps = deps,
    )
