/// Every row the setting table can hold.
public enum SettingKey: String, CaseIterable, Sendable {
    case appearance, background, speed, tabs
    case backgroundLook = "background-look"
    case photoFraming = "background-photo-framing"
    case folderOpacity = "folder_opacity"
    case libraryLayout = "library_layout"
    case randomPastelDefault = "random_pastel_default"
    case tabOrder = "tab_order"
    case selectedTab = "selected_tab"
    case autoDownloadNew = "auto_download_new"
    case deletePlayed = "delete_played"
    case transcriptsWithDownloads = "transcripts_with_downloads"
    case autoTranscribe = "auto_transcribe"
    case storageCap = "storage_cap"
    case soundMix = "sound_mix"
    case thumbPiano = "thumb_piano"
    case pianoKey = "piano_key"
    case pianoScale = "piano_scale"
    case pianoTimbre = "piano_timbre"
    case musicSection = "music_section"
    case musicSortAlbums = "music_sort_albums"
    case musicSortAlbumsReversed = "music_sort_albums_reversed"
    case musicSortArtists = "music_sort_artists"
    case musicSortArtistsReversed = "music_sort_artists_reversed"
    case musicSortSongs = "music_sort_songs"
    case musicSortSongsReversed = "music_sort_songs_reversed"
    case musicSortPlaylists = "music_sort_playlists"
    case musicSortPlaylistsReversed = "music_sort_playlists_reversed"
    case musicOpened = "music_opened"
    case musicQueue = "music_queue"
    case musicPosition = "music_position"
    case nowPlaying = "now_playing"
    case upNext = "up_next"
    case queuedSound = "queued_sound"
    case mixedPlaylists = "mixed_playlists"

    /// Whether a backup copies it as it is.
    var isBackedUp: Bool {
        switch self {
        case .appearance, .background, .speed, .tabs, .backgroundLook, .folderOpacity, .libraryLayout,
             .randomPastelDefault, .tabOrder, .autoDownloadNew, .deletePlayed, .transcriptsWithDownloads,
             .autoTranscribe, .storageCap, .soundMix, .thumbPiano, .pianoKey, .pianoScale, .pianoTimbre,
             .musicSection, .musicSortAlbums, .musicSortAlbumsReversed, .musicSortArtists, .musicSortArtistsReversed,
             .musicSortSongs, .musicSortSongsReversed, .musicSortPlaylists, .musicSortPlaylistsReversed:
            true
        // Row ids, which `Backup` writes as feed and guid.
        case .nowPlaying, .upNext, .mixedPlaylists: false
        // This phone's music library, its photo, and where it was.
        case .musicOpened, .musicQueue, .musicPosition, .photoFraming, .selectedTab, .queuedSound: false
        }
    }
}
