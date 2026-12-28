"""Everything an effect builds and has to pass."""

load(":plugin.bzl", "audio_plugin")

def effect_plugin(name, **kwargs):
    """Declares a plug-in that works on sound. See audio_plugin for the arguments."""
    audio_plugin(name = name, is_synth = False, **kwargs)
