"""Everything a synth builds and has to pass."""

load(":architecture.bzl", "plugin_page")
load(":plugin.bzl", "audio_plugin")

def synth_plugin(name, **kwargs):
    """Declares a plug-in that plays notes. See audio_plugin for the arguments.

    It needs a docs/ARCHITECTURE.md, which can name anything in this package or in
    libs/audio.
    """
    audio_plugin(name = name, kind = "synth", **kwargs)
    plugin_page(name)
