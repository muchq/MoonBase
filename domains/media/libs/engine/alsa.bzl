"""What links with sound or MIDI devices needs."""

# ALSA is the player's own, and may be newer than what this links with.
ALSA_LINKOPTS = select({
    "@platforms//os:linux": ["-Wl,--allow-shlib-undefined"],
    "//conditions:default": [],
})
