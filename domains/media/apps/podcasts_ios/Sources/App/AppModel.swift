import Foundation
import Observation
import PodcastKit

/// The app's state and the one path every UI and remote-control action takes,
/// so Now Playing stays in step with the player.
@MainActor
@Observable
final class AppModel {
    let library: Library
    let player: Player
    let music: MusicPlayer
    var musicSection: MusicSection = .albums {
        didSet { try? library.setSetting(.musicSection, to: musicSection.rawValue) }
    }
    private var musicSorts: [MusicSection: MusicSort] = [:]
    var musicSort: MusicSort {
        get { musicSorts[musicSection] ?? .name }
        set {
            musicSorts[musicSection] = newValue
            library.setMusicSort(newValue, for: musicSection)
        }
    }
    private var reversedSorts: [MusicSection: Set<MusicSort>] = [:]
    var musicSortReversed: Bool {
        get { reversedSorts[musicSection]?.contains(musicSort) == true }
        set {
            var sorts = reversedSorts[musicSection] ?? []
            if newValue { sorts.insert(musicSort) } else { sorts.remove(musicSort) }
            reversedSorts[musicSection] = sorts
            library.setReversedMusicSorts(sorts, for: musicSection)
        }
    }
    var selectedTab: AppTab {
        didSet { library.selectTab(selectedTab) }
    }
    let search: Search
    let downloads: Downloads
    let transcripts: Transcripts
    let transcriptions: Transcriptions
    let sound: SoundMachine
    let queuedSound: QueuedSound
    /// Counts steps for the Steps tab.
    @ObservationIgnored let pedometer: any Pedometer
    private(set) var podcasts: [Podcast] = []
    private(set) var folders: [Folder] = []
    private(set) var isRefreshing = false
    /// Bumped after library writes; views that query the library read it.
    private(set) var revision = 0
    /// Bumped when a setting read from the library changes. Apart from
    /// `revision`, so a reload doesn't redraw the tab bar and every open menu.
    private var settingsRevision = 0
    var errorMessage: String?
    /// Asked to unsubscribe from, awaiting confirmation.
    var unsubscribing: Podcast?
    /// `-demo`: a throwaway seeded library that never touches the network,
    /// for UI tests and screenshots.
    let isDemo: Bool
    /// List or artwork grid, for the library and its folders.
    var libraryLayout: LibraryLayout = .grid {
        didSet { try? library.setLibraryLayout(libraryLayout) }
    }

    private(set) var randomPastelDefault = false
    @ObservationIgnored var podcastPastels = PodcastPastels()

    /// The background's photo, when it has one.
    let backgroundPhoto: BackgroundPhoto
    /// Bumped when the photo is replaced, so the background reads it again.
    private(set) var photoRevision = 0
    /// How far the background is held back behind the rows. Live while a
    /// slider moves; `keepBackgroundLook` saves it.
    var backgroundLook = BackgroundLook()
    /// Settings: how solid folder tiles are. Kept once the slider lets go.
    var folderOpacity = 1.0
    /// Which part of the photo shows.
    var photoFraming = PhotoFraming() {
        didSet { try? library.setPhotoFraming(photoFraming) }
    }
    /// Settings is up. Presented over the tab bar, not from the library inside
    /// it, so the bar can be rebuilt under it.
    var showingSettings = false
    /// Sheets up over the library; its animation holds still while any is.
    var sheets = 0
    /// `-demoRedraw`: bumped twice a second and read by the shelf grid, so it
    /// redraws under an open menu as it does when the library reloads. For UI tests.
    private(set) var redraws = 0

    /// The demo's library as seeded. UI tests import it, since they can't drive the file picker.
    @ObservationIgnored private(set) var demoBackup: Data?

    @ObservationIgnored private let refresher: Refresher
    @ObservationIgnored private let fetcher: FeedFetcher
    @ObservationIgnored private let engine = AVEngine()
    @ObservationIgnored private let transport: any AttachedTransport
    /// Whether this phone can transcribe at all: some older ones have no model.
    @ObservationIgnored private let canTranscribe: Bool
    @ObservationIgnored private var nowPlaying: NowPlaying?

    init(demo: Bool = ProcessInfo.processInfo.arguments.contains("-demo")) {
        isDemo = demo
        let demoDownloads = demo && ProcessInfo.processInfo.arguments.contains("-demoDownloads")
        transport = demoDownloads ? DemoTransport() : BackgroundTransport()
        canTranscribe = demoDownloads || SpeechTranscription.isAvailable
        pedometer = demo ? DemoPedometer() : CorePedometer()
        // A UI test can reuse its own throwaway library across two launches.
        let demoID = ProcessInfo.processInfo.environment["DEMO_LIBRARY_ID"].flatMap(UUID.init(uuidString:)) ?? UUID()
        let directory = demo ? URL.temporaryDirectory.appending(path: "demo-\(demoID)") : URL.applicationSupportDirectory
        var downloadsDirectory = directory.appending(path: "Downloads")
        let photo = BackgroundPhoto(directory: directory)
        backgroundPhoto = photo
        do {
            try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
            let path = directory.appending(path: "library.sqlite").path
            let seed = demo && !FileManager.default.fileExists(atPath: path)
            library = try Library(database: Database(path: path))
            downloads = try Downloads(library: library, transport: transport, directory: downloadsDirectory)
            if seed {
                let arguments = ProcessInfo.processInfo.arguments
                // `-demoEmpty`: a new user's library.
                if !arguments.contains("-demoEmpty") { try DemoLibrary.seed(library, now: .now) }
                // `-demoFolders N`: empty folders enough to scroll a long-press menu.
                if let flag = arguments.firstIndex(of: "-demoFolders"), flag + 1 < arguments.count,
                   let count = Int(arguments[flag + 1]), count > 0 {
                    for n in 1...count { _ = try library.createFolder(named: "Shelf \(n)") }
                }
                // For UI tests of rows, which the default grid doesn't have.
                if arguments.contains("-demoList") { try library.setLibraryLayout(.list) }
                demoBackup = try library.exportBackup()
                // A photo already chosen, so the UI tests can show the Photo background.
                if let icon = Bundle.main.url(forResource: "AppIconSmall", withExtension: "png") {
                    try photo.save(Data(contentsOf: icon))
                }
            }
        } catch {
            fatalError("Cannot open the library: \(error)")
        }
        selectedTab = library.lastTab()
        photoFraming = (try? library.photoFraming()) ?? PhotoFraming()
        queuedSound = QueuedSound(library: library, output: LazySoundOutput { AVSoundOutput() })
        sound = SoundMachine(mix: SoundMix(), output: LazySoundOutput { AVSoundOutput() })
        // Episodes can be downloaded again; they don't belong in a backup.
        var values = URLResourceValues()
        values.isExcludedFromBackup = true
        try? downloadsDirectory.setResourceValues(values)
        player = Player(library: library, engine: engine)
        music = MusicPlayer(demo: demo, library: library, episodes: player)
        let client = URLSessionClient()
        let feeds: HTTPClient = demo ? DemoFeed() : client
        refresher = Refresher(library: library, client: feeds)
        fetcher = FeedFetcher(client: feeds)
        search = Search(directory: PodcastDirectory(client: client))
        transcripts = Transcripts(library: library, client: client)
        transcriptions = Transcriptions(transcripts: transcripts,
                                        transcriber: demoDownloads ? DemoTranscriber() as any Transcriber : SpeechTranscription())
        // Waits out Low Power Mode, and goes on once it ends.
        transcriptions.isPaused = { ProcessInfo.processInfo.isLowPowerModeEnabled }
        // AVEngine delivers these on the main queue.
        engine.onTick = { [weak self] in MainActor.assumeIsolated { self?.tick() } }
        engine.onFinish = { [weak self] in MainActor.assumeIsolated { self?.didFinish() } }
        engine.onInterruption = { [weak self] event in MainActor.assumeIsolated { self?.interrupted(event) } }
        player.source = { [downloads] in downloads.playableURL(for: $0) }
        // Queued episodes are kept for listening offline.
        downloads.protected = { [player] in Set([player.current?.id].compactMap { $0 } + player.upNext) }
        downloads.playing = { [player] in player.current?.id }
        // A streamed episode downloads meanwhile, and moves onto its file
        // once it lands. Not in the demo, which stays off the network.
        if !demo { player.played = { [downloads] in try? downloads.cache($0) } }
        downloads.finished = { [weak self] id in
            self?.player.reloadSource()
            self?.autoTranscribe(episodeIDs: [id])
        }
        transport.attach(downloads)
        // Where the last session left off, paused.
        try? player.restore()
        readSettings()
        nowPlaying = NowPlaying(model: self)
        music.beforePlay = { [weak self] in
            guard let self else { return }
            self.queuedSound.stop()
            if self.player.isPlaying { self.pause() }
            else { self.player.pause() }
        }
        music.changed = { [weak self] in self?.nowPlaying?.update() }
        music.continueQueue = { [weak self] in
            guard let self, self.player.nextQueued(music: self.music.catalog) != nil else { return false }
            self.playQueued(at: 0)
            return true
        }
        queuedSound.sleepExpired = { [player] in
            guard player.sleepRemaining == 0 else { return false }
            player.cancelSleepTimer()
            return true
        }
        queuedSound.changed = { [weak self] in
            guard let self else { return }
            if self.queuedSound.current != nil, let failure = self.queuedSound.failure { self.errorMessage = failure }
            self.nowPlaying?.update()
        }
        queuedSound.finished = { [weak self] in
            guard let self, self.player.nextQueued(music: self.music.catalog) != nil else { return }
            self.playQueued(at: 0)
        }
        music.restoreIfNeeded()
        reload()
        nowPlaying?.update()
        if demo && ProcessInfo.processInfo.arguments.contains("-demoRedraw") {
            Task { [weak self] in
                while (try? await Task.sleep(for: .milliseconds(500))) != nil { self?.redraws += 1 }
            }
        }
        // As refreshes and downloads do, but without end. For UI tests.
        if demo && ProcessInfo.processInfo.arguments.contains("-demoReload") {
            Task { [weak self] in
                while (try? await Task.sleep(for: .milliseconds(500))) != nil {
                    self?.reload()
                    self?.podcasts[0].lastRefreshedAt = .now
                    self?.isRefreshing.toggle()
                }
            }
        }
        Task {
            await syncDownloads()
            await prefetchTranscripts()
            // Picks up what a relaunch, or Low Power Mode, left undone.
            autoTranscribe(episodeIDs: downloadedEpisodes().map(\.id))
        }
        // For the app's lifetime, like the model.
        _ = NotificationCenter.default.addObserver(forName: .NSProcessInfoPowerStateDidChange, object: nil, queue: .main) { [weak self] _ in
            MainActor.assumeIsolated { self?.transcriptions.resume() }
        }
    }

    /// The settings held here rather than read from the library each time.
    private func readSettings() {
        musicSection = (try? library.setting(.musicSection)).flatMap(MusicSection.init(rawValue:)) ?? .albums
        for section in MusicSection.allCases {
            musicSorts[section] = library.musicSort(for: section)
            reversedSorts[section] = library.reversedMusicSorts(for: section)
        }
        libraryLayout = (try? library.libraryLayout()) ?? .grid
        randomPastelDefault = (try? library.randomPastelDefault()) ?? false
        backgroundLook = (try? library.backgroundLook()) ?? BackgroundLook()
        folderOpacity = (try? library.folderOpacity()) ?? 1
        sound.mix = (try? library.soundMix()) ?? SoundMix()
        settingsRevision += 1
    }

    // MARK: library

    func reload() {
        podcasts = (try? library.podcasts()) ?? []
        // Unchanged, it's left alone: a menu listing them stays put.
        let latest = (try? library.folders()) ?? []
        if folders != latest { folders = latest }
        revision += 1
    }

    var shelf: Shelf { Shelf(folders: folders, podcasts: podcasts) }

    func episodes(of podcast: Podcast) -> [Episode] {
        (try? library.episodes(podcastID: podcast.id)) ?? []
    }

    func isSubscribed(_ feedURL: URL) -> Bool {
        podcasts.contains { $0.feedURL == feedURL }
    }

    /// Loads a feed for preview without subscribing.
    func preview(_ feedURL: URL) async throws -> ParsedFeed {
        guard case .updated(let feed, _) = try await fetcher.fetch(feedURL, validators: Validators()) else {
            throw FeedError.notAFeed
        }
        return feed
    }

    /// An episode of a previewed feed, to play or open, or nil with `errorMessage` set.
    func keep(_ episode: ParsedEpisode, of feed: ParsedFeed, at feedURL: URL) -> Episode? {
        do {
            return try library.keep(episode, of: feed, at: feedURL)
        } catch {
            errorMessage = "Couldn't open that episode: \(error.localizedDescription)"
            return nil
        }
    }

    func subscribe(to url: URL) async -> Bool {
        do {
            _ = try await refresher.subscribe(feedURL: url)
            reload()
            await syncDownloads()
            return true
        } catch {
            errorMessage = "Couldn't load that feed: \(error.localizedDescription)"
            return false
        }
    }

    /// A picked file, or nil with `errorMessage` set.
    func readImport(_ file: URL) -> Data? {
        let scoped = file.startAccessingSecurityScopedResource()
        defer { if scoped { file.stopAccessingSecurityScopedResource() } }
        do {
            return try Data(contentsOf: file)
        } catch {
            errorMessage = Self.importMessage(error)
            return nil
        }
    }

    /// A file that can't be read doesn't ask: importing it says what's wrong.
    func asksBeforeImporting(_ data: Data) -> Bool { (try? library.asksBeforeImporting(data)) ?? false }

    /// An OPML file, or a backup, which brings its settings too if `replacingSettings`.
    func importOPML(_ data: Data, replacingSettings: Bool) async {
        guard !isRefreshing else {
            errorMessage = "A refresh is running. Try the import again when it finishes."
            return
        }
        var notes: [String] = []
        do {
            if try player.importOPML(data, replacingSettings: replacingSettings) {
                notes.append("Your background photo isn't in the backup. Choose it again in Settings.")
            }
        } catch {
            errorMessage = Self.importMessage(error)
            return
        }
        readSettings()
        reload()
        if tabs.contains(.music) { music.prepare() }
        nowPlaying?.update()
        // The demo stays off the network.
        if !isDemo {
            isRefreshing = true
            let report = await refresher.refreshAll()
            isRefreshing = false
            reload()
            await syncDownloads()
            if !report.failed.isEmpty {
                notes.append("\(report.failed.count) feeds didn't load. They're kept and will retry on the next refresh.")
            }
        }
        if !notes.isEmpty { errorMessage = notes.joined(separator: "\n\n") }
    }

    private static func importMessage(_ error: Error) -> String { "Couldn't import that file: \(error.localizedDescription)" }

    func refreshAll() async {
        // The demo is offline; `-demoRefresh` shows a refresh as long as a real one can take, for UI tests.
        if isDemo && !ProcessInfo.processInfo.arguments.contains("-demoRefresh") { return }
        guard !isRefreshing else { return }
        isRefreshing = true
        if isDemo {
            try? await Task.sleep(for: .seconds(8))
            isRefreshing = false
            return
        }
        _ = await refresher.refreshAll()
        isRefreshing = false
        reload()
        await syncDownloads()
        await prefetchTranscripts()
    }

    func unsubscribe(_ podcast: Podcast) {
        do {
            try player.forgetPodcast(podcast.id)
            nowPlaying?.update()
            try downloads.removePodcast(podcast.id)
        } catch {
            errorMessage = "Couldn't unsubscribe: \(error.localizedDescription)"
        }
        reload()
    }

    func setPlayed(_ played: Bool, _ episode: Episode) {
        try? player.setPlayed(played, episodeID: episode.id)
        revision += 1
        cleanUpDownloads()
    }

    /// Subscribed to or not: an episode can be played from a feed's preview.
    func podcast(id: Int64) -> Podcast? { podcasts.first { $0.id == id } ?? (try? library.podcast(id: id)) ?? nil }

    func episode(id: Int64) -> Episode? { try? library.episode(id: id) }

    // MARK: folders

    /// Asks the library screen for a new folder's name; the podcast, if any,
    /// is filed in it. Menus can't host the alert: they're gone by then.
    var isNamingFolder = false
    var podcastForNewFolder: Podcast?

    func requestNewFolder(for podcast: Podcast? = nil) {
        podcastForNewFolder = podcast
        isNamingFolder = true
    }

    func saveNewFolder(named name: String) {
        guard let id = createFolder(named: name) else { return }
        if let podcast = podcastForNewFolder { move(podcast, to: id) }
        podcastForNewFolder = nil
    }

    func isFolderNameTaken(_ name: String, except id: Int64?) -> Bool {
        (try? library.isFolderNameTaken(name, except: id)) ?? false
    }

    /// Returns the new folder, or nil with `errorMessage` set.
    @discardableResult
    func createFolder(named name: String) -> Int64? {
        defer { reload() }
        do {
            return try library.createFolder(named: name)
        } catch {
            errorMessage = Self.folderMessage(error)
            return nil
        }
    }

    func renameFolder(_ folder: Folder, to name: String) {
        do {
            try library.renameFolder(folder.id, to: name)
        } catch {
            errorMessage = Self.folderMessage(error)
        }
        reload()
    }

    func deleteFolder(_ folder: Folder) {
        do {
            try library.deleteFolder(folder.id)
        } catch {
            errorMessage = "Couldn't delete it: \(error.localizedDescription)"
        }
        reload()
    }

    /// `ids`: one list, a folder's podcasts or the unfiled ones, in its new order.
    func reorderPodcasts(_ ids: [Int64]) {
        do {
            try library.reorderPodcasts(ids)
        } catch {
            errorMessage = "Couldn't reorder: \(error.localizedDescription)"
        }
        reload()
    }

    /// A drag in the library's one list.
    func reorder(_ order: (folders: [Int64], unfiled: [Int64])) {
        do {
            try library.reorderFolders(order.folders)
            try library.reorderPodcasts(order.unfiled)
        } catch {
            errorMessage = "Couldn't reorder: \(error.localizedDescription)"
        }
        reload()
    }

    /// A one-time sort: the folders, or one list of podcasts (nil: unfiled).
    func sortFoldersAlphabetically() {
        do {
            try library.sortFoldersAlphabetically()
        } catch {
            errorMessage = "Couldn't sort: \(error.localizedDescription)"
        }
        reload()
    }

    func sortPodcastsAlphabetically(in folderID: Int64?) {
        do {
            try library.sortPodcastsAlphabetically(in: folderID)
        } catch {
            errorMessage = "Couldn't sort: \(error.localizedDescription)"
        }
        reload()
    }

    func move(_ podcast: Podcast, to folderID: Int64?) {
        move([podcast.id], to: folderID)
    }

    func move(_ podcastIDs: [Int64], to folderID: Int64?) {
        do {
            try library.move(podcastIDs: podcastIDs, to: folderID)
        } catch {
            errorMessage = "Couldn't move it: \(error.localizedDescription)"
        }
        reload()
    }

    private static func folderMessage(_ error: Error) -> String {
        switch error as? FolderError {
        case .emptyName: "A folder needs a name."
        case .nameTaken: "There's already a folder with that name."
        case nil: "Couldn't save the folder: \(error.localizedDescription)"
        }
    }

    // MARK: downloads

    func download(_ episode: Episode) {
        do {
            try downloads.download(episode)
        } catch {
            errorMessage = "Couldn't download: \(error.localizedDescription)"
        }
    }

    func unplayedToDownload(_ podcast: Podcast) -> Int {
        _ = downloads.changes
        return (try? downloads.unplayedNotKept(podcastID: podcast.id).count) ?? 0
    }

    func downloadUnplayed(_ podcast: Podcast) {
        do {
            try downloads.downloadUnplayed(podcastID: podcast.id)
        } catch {
            errorMessage = "Couldn't download: \(error.localizedDescription)"
        }
    }

    /// Downloaded, downloading, or waiting to.
    func hasDownload(_ episode: Episode) -> Bool {
        downloads.isKept(episode)
    }

    /// The current episode switches to streaming where it is.
    func deleteDownload(_ episode: Episode) {
        do {
            try downloads.delete(episode.id)
        } catch {
            errorMessage = "Couldn't remove the download: \(error.localizedDescription)"
        }
        if player.current?.id == episode.id {
            player.reloadSource()
            nowPlaying?.update()
        }
    }

    /// Settings: podcasts added from now on start with auto-download on.
    var autoDownloadsNewPodcasts: Bool {
        get {
            _ = settingsRevision
            return (try? library.autoDownloadsNewPodcasts()) ?? false
        }
        set {
            try? library.setAutoDownloadsNewPodcasts(newValue)
            settingsRevision += 1
        }
    }

    /// Settings: a played episode's download is deleted once it's no longer
    /// the current episode.
    var deletesPlayedDownloads: Bool {
        get {
            _ = downloads.changes
            return (try? library.deletesPlayedDownloads()) ?? false
        }
        set {
            do {
                try downloads.setDeletesPlayed(newValue)
            } catch {
                errorMessage = "Couldn't change that: \(error.localizedDescription)"
            }
        }
    }

    var appearance: AppAppearance {
        get {
            _ = settingsRevision
            return (try? library.appearance()) ?? .system
        }
        set {
            try? library.setAppearance(newValue)
            settingsRevision += 1
        }
    }

    /// Settings: what the library sits on.
    var background: Background {
        get {
            _ = settingsRevision
            return (try? library.background()) ?? .none
        }
        set {
            try? library.setBackground(newValue)
            settingsRevision += 1
        }
    }

    func keepBackgroundLook() { try? library.setBackgroundLook(backgroundLook) }

    func keepFolderOpacity() { try? library.setFolderOpacity(folderOpacity) }

    func keepSoundMix() { try? library.setSoundMix(sound.mix) }

    /// Settings: the screens the tab bar holds.
    var tabs: [AppTab] {
        _ = settingsRevision
        return (try? library.tabs()) ?? AppTab.defaults
    }

    /// Every tab, shown or not, in Settings' order.
    var tabOrder: [AppTab] {
        _ = settingsRevision
        return (try? library.tabOrder()) ?? AppTab.allCases
    }

    func moveTabs(_ offsets: IndexSet, to destination: Int) {
        try? library.setTabOrder(tabOrder.moving(offsets, to: destination))
        settingsRevision += 1
    }

    func setTab(_ tab: AppTab, shown: Bool) {
        try? library.setTab(tab, shown: shown)
        settingsRevision += 1
        if tab == .music && shown { music.prepare() }
    }

    /// Settings: deleting a download deletes its episode's transcript too.
    var deletesTranscriptsWithDownloads: Bool {
        get {
            _ = settingsRevision
            return (try? library.deletesTranscriptsWithDownloads()) ?? false
        }
        set {
            try? library.setDeletesTranscriptsWithDownloads(newValue)
            settingsRevision += 1
        }
    }

    /// Keeps the app's own copy of a photo from the photo library and shows it.
    func setBackgroundPhoto(_ data: Data) {
        do {
            try backgroundPhoto.save(data)
            photoFraming = PhotoFraming()
            photoRevision += 1
            background = .photo
        } catch {
            errorMessage = "Couldn't keep that photo: \(error.localizedDescription)"
        }
    }

    /// Played state or the current episode changed.
    private func cleanUpDownloads() {
        try? downloads.cleanUp()
    }

    /// The subscriptions and their folders as an OPML file to share, in library order.
    func exportOPML() -> URL? { write("TippyCasts.opml", library.exportOPML) }

    /// Those, and the listening history, Up Next, playlists and settings.
    func exportBackup() -> URL? { write("TippyCasts Backup.opml", library.exportBackup) }

    private func write(_ name: String, _ contents: () throws -> Data) -> URL? {
        let file = URL.temporaryDirectory.appending(path: name)
        do {
            try contents().write(to: file, options: .atomic)
            return file
        } catch {
            errorMessage = "Couldn't export: \(error.localizedDescription)"
            return nil
        }
    }

    func setAutoDownload(_ on: Bool, _ podcast: Podcast) {
        try? library.setAutoDownload(on, podcastID: podcast.id)
        reload()
    }

    func setRandomPastelDefault(_ on: Bool) {
        do {
            try library.setRandomPastelDefault(on)
            randomPastelDefault = on
        } catch {
            errorMessage = "Couldn't change that: \(error.localizedDescription)"
        }
    }

    func setRandomPastel(_ preference: PodcastPastelPreference, _ podcast: Podcast) {
        do {
            try library.setRandomPastel(preference, podcastID: podcast.id)
            reload()
        } catch {
            errorMessage = "Couldn't change that: \(error.localizedDescription)"
        }
    }

    /// A show's own delete-once-played setting. Nil follows Settings.
    func setDeletesPlayed(_ on: Bool?, _ podcast: Podcast) {
        do {
            try downloads.setDeletesPlayed(on, podcastID: podcast.id)
        } catch {
            errorMessage = "Couldn't change that: \(error.localizedDescription)"
        }
        reload()
    }

    func downloadedEpisodes() -> [Episode] { (try? downloads.kept()) ?? [] }
    func pendingDownloads() -> [Episode] { (try? downloads.waiting()) ?? [] }
    func downloadBytes() -> Int64 { (try? downloads.totalBytes()) ?? 0 }

    var storageCap: Int64? {
        get {
            _ = downloads.changes
            return try? library.storageCap()
        }
        set {
            do {
                try downloads.setStorageCap(newValue)
            } catch {
                errorMessage = "Couldn't change the limit: \(error.localizedDescription)"
            }
        }
    }

    private func syncDownloads() async {
        do {
            try await downloads.sync()
        } catch {
            errorMessage = "Couldn't check downloads: \(error.localizedDescription)"
        }
    }

    // MARK: transcripts

    /// Off the main actor: a common word across many transcripts takes a
    /// noticeable fraction of a second.
    func searchTranscripts(_ query: String, podcastID: Int64? = nil) async -> [EpisodeMatches] {
        let library = library
        return await Task.detached { (try? library.searchEpisodes(query, podcastID: podcastID)) ?? [] }.value
    }

    /// Queued downloads too: the transcript doesn't wait for the audio.
    /// Offline is fine: what's missing is fetched on the next refresh, or
    /// when the transcript is opened.
    private func prefetchTranscripts() async {
        try? await transcripts.prefetch(downloadedEpisodes() + pendingDownloads())
    }

    /// Read fresh: a download can finish while the transcript screen is up.
    func transcribeOffer(for episode: Episode) -> TranscribeOffer {
        let url = downloads.playableURL(for: self.episode(id: episode.id) ?? episode)
        return TranscribeOffer(speech: SpeechTranscription.isAvailable, file: url.isFileURL ? url : nil)
    }

    func transcribe(_ episode: Episode, file: URL) -> Task<Transcript?, Error> {
        transcriptions.start(episode, file: file)
    }

    /// Settings: Steps' bars play notes when touched.
    var thumbPiano: Bool {
        get {
            _ = settingsRevision
            return (try? library.thumbPiano()) ?? false
        }
        set {
            try? library.setThumbPiano(newValue)
            settingsRevision += 1
        }
    }

    var pianoTuning: PianoTuning {
        get {
            _ = settingsRevision
            return (try? library.pianoTuning()) ?? PianoTuning(key: 0, scale: .major)
        }
        set {
            try? library.setPianoTuning(newValue)
            settingsRevision += 1
        }
    }

    var pianoTimbre: PluckSynth.Timbre {
        get {
            _ = settingsRevision
            return (try? library.pianoTimbre()) ?? .balafon
        }
        set {
            try? library.setPianoTimbre(newValue)
            settingsRevision += 1
        }
    }

    /// Made on the first note.
    @ObservationIgnored private var piano: AVPianoOutput?

    func pluck(_ frequency: Double) {
        if piano == nil { piano = AVPianoOutput() }
        piano?.pluck(frequency, pianoTimbre)
        pianoRunning = piano?.isRunning ?? false
    }

    func stopPiano() {
        piano?.stop()
        pianoRunning = false
    }

    /// Whether the piano's audio engine runs; Steps shows it to UI tests.
    private(set) var pianoRunning = false

    /// Settings: a download with no transcript is transcribed on the iPhone.
    var autoTranscribesDownloads: Bool {
        get {
            _ = settingsRevision
            return (try? library.autoTranscribesDownloads()) ?? false
        }
        set {
            try? library.setAutoTranscribesDownloads(newValue)
            settingsRevision += 1
            if newValue { autoTranscribe(episodeIDs: downloadedEpisodes().map(\.id)) }
        }
    }

    func setAutoTranscribes(_ on: Bool?, _ podcast: Podcast) {
        do {
            try library.setAutoTranscribes(on, podcastID: podcast.id)
        } catch {
            errorMessage = "Couldn't change that: \(error.localizedDescription)"
        }
        reload()
        autoTranscribe(episodeIDs: downloadedEpisodes().filter { $0.podcastID == podcast.id }.map(\.id))
    }

    /// Queues those that qualify; the queue checks again when each one's turn comes.
    private func autoTranscribe(episodeIDs: [Int64]) {
        guard canTranscribe else { return }
        for id in episodeIDs where (try? transcripts.wantsAutoTranscription(episodeID: id)) == true {
            guard let episode = episode(id: id) else { continue }
            let url = downloads.playableURL(for: episode)
            if url.isFileURL { transcriptions.enqueue(episode, file: url) }
        }
    }

    // MARK: playback

    var upcomingItems: [PlayableItem] {
        music.queue.upcoming.map(PlayableItem.song) + player.pending
    }

    var hasUpcomingItems: Bool {
        !music.queue.upcoming.isEmpty || !player.pending.isEmpty
    }

    func clearUpNext() {
        music.clearUpcoming()
        player.clearUpNext()
    }

    func playPlaylist(_ playlist: MixedPlaylist) {
        guard !playlist.items.isEmpty else { return }
        music.stop()
        queuedSound.stop()
        player.unload()
        player.loadPlaylist(playlist)
        if player.hasQueuedSongs { music.prepare() }
        if player.nextQueued(music: music.catalog) != nil {
            playQueued(at: 0)
        } else if player.pending.isEmpty {
            errorMessage = "No items in this playlist are currently available."
        } else {
            errorMessage = "The playlist is in Up Next. Open Music to check access, then tap the first song."
        }
        libraryChanged()
    }

    func enqueueSound(minutes: Int, next: Bool) {
        guard let item = TimedMix(sound.mix, duration: Double(minutes) * 60) else { return }
        music.shareUpcoming()
        player.enqueueSound(item, next: next)
    }

    private func playSound(_ item: TimedMix) {
        music.yieldToPodcast()
        player.pause()
        sound.stop()
        queuedSound.play(item)
    }

    func enqueue(_ episode: Episode, next: Bool) {
        music.shareUpcoming()
        if next { player.playNext(episode) } else { player.playLast(episode) }
    }

    func playQueued(at index: Int) {
        guard player.pending.indices.contains(index) else { return }
        switch player.pending[index] {
        case let .episode(id), let .replayEpisode(id):
            if let episode = try? library.episode(id: id) { play(episode) }
        case let .song(id):
            guard let song = music.catalog?.song(id: id) else { return }
            music.play([song])
            if music.current?.id == id { player.removeQueued(at: IndexSet(integer: index)) }
        case let .sound(item):
            // Establish queued_sound before dropping the Up Next row, so a
            // failed write or kill cannot lose the mix from both places.
            playSound(item)
            player.removeQueued(at: IndexSet(integer: index))
        }
    }

    func play(_ episode: Episode, from position: TimeInterval? = nil) {
        startPlaying {
            if let position { try player.play(episode, from: position) } else { try player.play(episode) }
        }
    }

    func play(_ hit: TranscriptHit) {
        startPlaying { try player.play(hit) }
    }

    private func startPlaying(_ start: () throws -> Void) {
        do {
            queuedSound.stop()
            music.yieldToPodcast()
            try AudioSession.activate()
            try start()
        } catch {
            errorMessage = "Couldn't play: \(error.localizedDescription)"
        }
        libraryChanged()
    }

    func togglePlayPause() {
        queuedSound.stop()
        music.yieldToPodcast()
        if !player.isPlaying { try? AudioSession.activate() }
        player.togglePlayPause()
        libraryChanged()
    }

    func pause() {
        player.pause()
        libraryChanged()
    }

    func skip(by seconds: TimeInterval) {
        player.skip(by: seconds)
        nowPlaying?.update()
    }

    func seek(to position: TimeInterval) {
        player.seek(to: position)
        nowPlaying?.update()
    }

    func cycleSpeed() {
        setSpeed(PlaybackRules.nextSpeed(after: player.speed))
    }

    /// May write the playing show's own speed, which its settings sheet reads.
    func setSpeed(_ speed: Float) {
        player.setSpeed(speed)
        reload()
        nowPlaying?.update()
    }

    func setDefaultSpeed(_ speed: Float) {
        player.setDefaultSpeed(speed)
        nowPlaying?.update()
    }

    /// A show's own speed; nil follows the default.
    func setSpeed(_ speed: Float?, _ podcast: Podcast) {
        do {
            try player.setSpeed(speed, podcastID: podcast.id)
        } catch {
            errorMessage = "Couldn't change that: \(error.localizedDescription)"
        }
        reload()
        nowPlaying?.update()
    }

    func saveProgress() {
        music.saveProgress()
        queuedSound.save()
        if music.current == nil && queuedSound.current == nil { player.tick() }
    }

    private func tick() {
        guard music.current == nil && queuedSound.current == nil else { return }
        let wasPlayed = player.current?.isPlayed
        player.tick()
        if player.current?.isPlayed != wasPlayed { revision += 1 }
        nowPlaying?.update()
    }

    private func interrupted(_ event: AVEngine.Interruption) {
        switch event {
        case .began:
            queuedSound.interruptionBegan()
            music.interrupted()
            player.interruptionBegan()
            sound.interruptionBegan()
        case .ended(let shouldResume):
            // Without the session there'd be no sound, so stay paused.
            let resume = shouldResume && (try? AudioSession.activate(music: music.current != nil)) != nil
            queuedSound.interruptionEnded(shouldResume: resume)
            music.ended(shouldResume: resume)
            player.interruptionEnded(shouldResume: resume)
            sound.interruptionEnded(shouldResume: resume)
        }
        nowPlaying?.update()
    }

    private func didFinish() {
        guard music.current == nil && queuedSound.current == nil else { return }
        if let song = player.didFinish(music: music.catalog, playSound: { [weak self] in self?.playSound($0) }) {
            music.play([song])
        }
        libraryChanged()
    }

    /// For actions that write progress or played state.
    private func libraryChanged() {
        revision += 1
        cleanUpDownloads()
        nowPlaying?.update()
    }
}
