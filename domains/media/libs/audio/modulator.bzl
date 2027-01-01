"""Everything a modulator builds and has to pass."""

load(":architecture.bzl", "architecture_test", "page_sources")
load(":plugin.bzl", "audio_plugin")

def modulator_plugin(name, **kwargs):
    """Declares a plug-in that notes play, and that moves other plug-ins. See audio_plugin.

    Its own sound is silence. What it makes goes out as MIDI and on outputs after the
    first, one channel each: see audio::Instrument. It has no app, as alone it does nothing.

    It needs a docs/ARCHITECTURE.md, which can name anything in this package or in
    libs/audio.
    """
    audio_plugin(name = name, kind = "modulator", **kwargs)
    page_sources(name = "sources")
    architecture_test(
        name = name + "_architecture_test",
        data = [
            ":sources",
            "//domains/media/libs/audio:sources",
        ],
    )
