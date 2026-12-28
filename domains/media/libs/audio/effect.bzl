"""Everything an effect builds and has to pass."""

load(":plugin.bzl", "audio_plugin")

def effect_plugin(name, plugin_code, srcs, hdrs = [], deps = [], version = "1.0.0"):
    """Declares a plug-in that works on sound. See audio_plugin for the arguments."""
    audio_plugin(
        name = name,
        srcs = srcs,
        hdrs = hdrs,
        is_synth = False,
        plugin_code = plugin_code,
        version = version,
        deps = deps,
    )
