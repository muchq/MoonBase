/// What each release changed, newest first, for About. The newest entry is
/// the app's version: a release adds its line here.
public enum Changelog {
    public struct Release: Sendable {
        public let version: String
        public let notes: [String]
    }

    public static let releases: [Release] = [
        Release(version: "1.0.17", notes: [
            "TippyCasts opens even when iOS's audio is slow to wake.",
        ]),
        Release(version: "1.0.16", notes: [
            "Adding podcasts to a folder has a splash of color.",
            "Buttons at the top of a screen have room for the underline Button Shapes gives them.",
        ]),
        Release(version: "1.0.15", notes: [
            "The Add button stays put when you search for podcasts to put in a folder.",
        ]),
        Release(version: "1.0.14", notes: [
            "Play episodes of a podcast before you subscribe to it.",
            "New libraries start as a grid of cover art. Switch between grid and list in the library's menu.",
        ]),
        Release(version: "1.0.13", notes: [
            "Rate, update or share TippyCasts from About.",
        ]),
        Release(version: "1.0.12", notes: [
            "The library's menu no longer loses your tap while podcasts refresh.",
        ]),
        Release(version: "1.0.11", notes: [
            "Download all of a podcast's unplayed episodes at once, in its Podcast Settings.",
        ]),
        Release(version: "1.0.10", notes: [
            "Back up your listening history, Up Next, playlists and settings along with your podcasts, in Settings › Library. Restore with Import OPML.",
        ]),
        Release(version: "1.0.9", notes: [
            "OPML keeps your folders: export them with your podcasts, and import them from TippyCasts or another app.",
        ]),
        Release(version: "1.0.8", notes: [
            "A menu keeps your tap when a refresh or download lands while it's open.",
        ]),
        Release(version: "1.0.7", notes: [
            "Slide across the Steps bars with Aahs or 808 and each note takes over from the last, so they no longer blur. Aahs glide from note to note.",
        ]),
        Release(version: "1.0.6", notes: [
            "Steps' piano has two organs: Pipe Organ, and Rock Organ through a spinning speaker that swirls from side to side. Try it in headphones.",
        ]),
        Release(version: "1.0.5", notes: [
            "Play an album, artist or playlist from the top of its page: Play sits next to Shuffle, and both are easier to read over a background.",
        ]),
        Release(version: "1.0.4", notes: [
            "Steps' piano has more sounds: 808, Aahs, FM Synth, a bassy Supersaw, and Random, which picks one for each note. Every sound plays at about the same volume.",
        ]),
        Release(version: "1.0.3", notes: [
            "Deep Space has a new sky in Light and Dark. Watch a moon orbit a ringed planet against glowing clouds and twinkling stars.",
        ]),
        Release(version: "1.0.2", notes: [
            "Choose System, Light or Dark in Settings → Appearance with any background. Landscape shows sunrise in Light and dusk in Dark.",
        ]),
        Release(version: "1.0.1", notes: [
            "Choose Light Landscape in Settings → Appearance for a pastel sunrise, drifting mountains and dark text.",
        ]),
        Release(version: "1.0.0", notes: [
            "TippyCasts 1.0.",
        ]),
        Release(version: "0.1.55", notes: [
            "Unsubscribe from a podcast's own page, in its menu.",
            "Episode, Podcast Settings, Now Playing, Up Next and Playlists go back from the top left, like Settings.",
            "One menu per screen: folders, podcast pages, albums, artists, playlists and Up Next use the same three-bar menu as every tab, with Settings and About at the top and the screen's own items, like Clear Up Next, below. The player's Up Next and Now Playing have no menu: Clear Up Next is a button there.",
        ]),
        Release(version: "0.1.54", notes: [
            "An episode you've started shows how much is left, with a bar for how far you got.",
        ]),
        Release(version: "0.1.53", notes: [
            "About goes back from the top left, like Settings.",
        ]),
        Release(version: "0.1.52", notes: [
            "Settings is a short list now: Playback, Appearance, Downloads & Transcripts, Library, Tab Bar and Steps each have their own screen, with what's set shown beside each one.",
            "Every tab has the menu now, with Settings and About at the top and that tab's own items below, like sorting on Music.",
            "The Steps chart's goal line no longer has a label covering the caption.",
            "Downloads & Transcripts explains itself in one line.",
            "Settings goes back from the top left on every screen; About is in the menu.",
        ]),
        Release(version: "0.1.51", notes: [
            "Turn on Play the Bars in Settings › Steps to play the week's bars as a balafon, a kalimba or a tongue drum: touch a bar, or drag across them. Pick the key and major or minor. The busiest day plays lowest, like a balafon's longest key.",
        ]),
        Release(version: "0.1.50", notes: [
            "Steps shows your daily average for the week. Tap a day's bar to see that day's count, and tap it again to go back to the average.",
        ]),
        Release(version: "0.1.49", notes: [
            "Turn on Transcribe downloads in Settings to transcribe each download that has no publisher transcript on your iPhone, one at a time, so its words show up in search. It waits while Low Power Mode is on.",
            "Choose Always or Never for one podcast in its Podcast Settings.",
        ]),
        Release(version: "0.1.48", notes: [
            "Transcript search shows one result per episode, with how often it matches and its best lines. Tap the episode to open it, or a line to play from there.",
            "Search one podcast's transcripts from the ⋯ menu on its page.",
        ]),
        Release(version: "0.1.47", notes: [
            "Turn on Random Pastel Backgrounds in Settings for all podcasts. Choose Always or Never in Podcast Settings for exceptions.",
        ]),
        Release(version: "0.1.46", notes: [
            "Turn on Random Pastel Background in Podcast Settings for a fresh gradient each time you open that show.",
        ]),
        Release(version: "0.1.45", notes: [
            "Pin Playlists in Settings → Tab Bar or open it from the Podcasts menu.",
            "Clear Up Next from Queue Options without interrupting playback or changing saved playlists.",
        ]),
        Release(version: "0.1.44", notes: [
            "Save Up Next as a playlist of episodes, songs and timed mixes. Rename, reorder and replay it from Up Next.",
        ]),
        Release(version: "0.1.43", notes: [
            "Queue your Sound mix for a set duration between songs and episodes. Pause or skip it from the mini player.",
        ]),
        Release(version: "0.1.42", notes: [
            "Reverse any Music sort. Each section remembers your direction for each sort.",
        ]),
        Release(version: "0.1.41", notes: [
            "Sort Music by name or recently added, by artist for albums and songs, or by song count for artists and playlists. Each section remembers its order.",
        ]),
        Release(version: "0.1.40", notes: [
            "Queue songs and albums alongside podcast episodes. Open Up Next to change their order.",
        ]),
        Release(version: "0.1.39", notes: [
            "While playing music, hold an album, artist or playlist to play all its songs next or last.",
        ]),
        Release(version: "0.1.38", notes: [
            "Music caches the library on this device. Reopen your last tab with your song and queue paused where you left off.",
            "Find About at the top of the Podcasts menu or in Settings to see the version and release notes.",
        ]),
        Release(version: "0.1.37", notes: [
            "Open Music from the Podcasts menu or add it in Settings → Tab Bar.",
            "Browse songs, artists, albums and playlists. Play local tracks with artwork, shuffle, repeat and a separate music queue.",
        ]),
        Release(version: "0.1.36", notes: ["Music Library Diagnostic is now always visible in About for this test build."]),
        Release(version: "0.1.35", notes: ["Internal testing update. No changes to podcast playback."]),
        Release(version: "0.1.34", notes: [
            "Sound shows the volume of each layer and checks the timer before resuming after a call.",
            "Open hidden tabs from the Podcasts menu.",
            "Playback controls are easier to tap and adapt to larger text.",
            "Retry failed downloads, searches, feeds and transcripts right where they failed.",
        ]),
        Release(version: "0.1.33", notes: ["Steps charts your week as bars, with your average and a 10,000-step goal. Touch a day to see its total."]),
        Release(version: "0.1.32", notes: [
            "Each podcast has its own settings, under its ⋯ menu: new-episode downloads, deleting played downloads, and its own speed.",
        ]),
        Release(version: "0.1.31", notes: [
            "Tabs have their own screen in Settings, and each has a handle to drag it into place.",
            "A reordered tab shows its own icon and screen.",
        ]),
        Release(version: "0.1.30", notes: [
            "An optional Steps tab: today's steps and the past week's, counted by your iPhone.",
            "Drag tabs into the order you like in Settings.",
        ]),
        Release(version: "0.1.29", notes: [
            "Sound has a timer, fading out over its last minute.",
            "The background you pick shows behind every tab and inside folders.",
        ]),
        Release(version: "0.1.28", notes: ["A Sound tab: mix white, pink and brown noise, under an episode or on its own."]),
        Release(version: "0.1.27", notes: ["A tab bar along the bottom: Podcasts, Up Next and Downloads. Pick its tabs in Settings."]),
        Release(version: "0.1.26", notes: ["In grid view, hold a cover over a folder for a moment and let go to put it in."]),
        Release(version: "0.1.25", notes: ["A cover dragged in the grid stays visible under your finger."]),
        Release(version: "0.1.24", notes: [
            "Transcribing on your iPhone shows how far along it is, and keeps going if you leave the transcript.",
            "Settings sets how solid folders look.",
            "Settings can delete an episode's transcript along with its download.",
        ]),
        Release(version: "0.1.23", notes: ["In grid view, press and drag a cover or folder to reorder it."]),
        Release(version: "0.1.22", notes: ["A podcast opened from the grid shows its cover right away."]),
        Release(version: "0.1.21", notes: ["A downloaded episode without a publisher transcript can be transcribed on your iPhone. The publisher's replaces it if one appears."]),
        Release(version: "0.1.20", notes: ["Picking from a cover's menu in the grid no longer leaves a ghost of the cover behind."]),
        Release(version: "0.1.19", notes: ["A cover's long-press menu in the grid holds still while you scroll it."]),
        Release(version: "0.1.18", notes: ["A podcast's page opens with its cover and what the show is about."]),
        Release(version: "0.1.17", notes: ["A finished episode leaves the player, unless Up Next has another."]),
        Release(version: "0.1.16", notes: ["A long-press menu holds still once its covers have loaded."]),
        Release(version: "0.1.15", notes: [
            "The library title and menu stay put while refreshing.",
            "Folder covers fit inside their tiles.",
            "Long-press a podcast to file it in one tap.",
        ]),
        Release(version: "0.1.14", notes: ["Unsubscribing asks first."]),
        Release(version: "0.1.13", notes: [
            "Streamed episodes download as they play, so a weak signal glitches for seconds, not the whole episode.",
            "Buffers two minutes ahead.",
            "What's new, here in About.",
        ]),
        Release(version: "0.1.12", notes: ["The playing episode moves onto its download once it lands."]),
        Release(version: "0.1.11", notes: ["Pauses for calls and resumes when they end."]),
        Release(version: "0.1.10", notes: ["Cover art stays cached across updates.", "Bordered sleep timer button."]),
        Release(version: "0.1.9", notes: ["Up Next queue.", "Sleep timer."]),
        Release(version: "0.1.8", notes: ["Position, dim and blur library backgrounds."]),
        Release(version: "0.1.7", notes: ["Custom library backgrounds."]),
        Release(version: "0.1.6", notes: ["One library title.", "Cover art on the lock screen."]),
        Release(version: "0.1.5", notes: ["TippyCasts title, About and Settings."]),
        Release(version: "0.1.4", notes: ["Cached artwork.", "Cat app icon."]),
        Release(version: "0.1.3", notes: ["Episode sheet with show notes."]),
        Release(version: "0.1.2", notes: ["Mini-player, library search and grid.", "Resumes where you were after a relaunch."]),
        Release(version: "0.1.1", notes: ["Named TippyCasts."]),
        Release(version: "0.1.0", notes: ["Subscriptions, folders, downloads and transcripts."]),
    ]
}
