"""Everything a synth builds and has to pass."""

load(":architecture.bzl", "architecture_test", "page_sources")
load(":plugin.bzl", "audio_plugin")

def synth_plugin(name, **kwargs):
    """Declares a plug-in that plays notes. See audio_plugin for the arguments.

    It needs a docs/ARCHITECTURE.md, which can name anything in this package or in
    libs/audio.
    """
    audio_plugin(name = name, is_synth = True, **kwargs)
    page_sources(name = "sources")
    architecture_test(
        name = name + "_architecture_test",
        data = [
            ":sources",
            "//domains/media/libs/audio:sources",
        ],
    )
