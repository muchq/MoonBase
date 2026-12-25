import PhotosUI
import PodcastKit
import SwiftUI
import UIKit

/// The app icon, small: About and the library's title.
struct AppIconImage: View {
    let size: CGFloat

    var body: some View {
        Image(uiImage: UIImage(named: "AppIconSmall") ?? UIImage())
            .resizable()
            .frame(width: size, height: size)
            .clipShape(RoundedRectangle(cornerRadius: size * 0.225, style: .continuous))
            .accessibilityHidden(true)
    }
}

struct AboutView: View {
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            List {
                Section {
                    VStack(spacing: 12) {
                        AppIconImage(size: 96)
                        Text("TippyCasts").font(.title.bold())
                        Text(AppInfo.version(Bundle.main.infoDictionary ?? [:]))
                            .foregroundStyle(.secondary)
                            .accessibilityIdentifier("about-version")
                        Text("Podcasts, your music, soothing sounds and your steps, in one app.")
                            .multilineTextAlignment(.center)
                    }
                    .frame(maxWidth: .infinity)
                    .listRowBackground(Color.clear)
                }
                Section {
                    // The listing is where people rate, review and update.
                    Link(destination: AppStore.page) {
                        Label("Rate or Update in the App Store", systemImage: "star")
                    }
                    .accessibilityIdentifier("about-app-store")
                    ShareLink(item: AppStore.page) {
                        Label("Share TippyCasts", systemImage: "square.and.arrow.up")
                    }
                    .accessibilityIdentifier("about-share")
                }
                Section {
                    Text("What's New")
                        .font(.title2.bold())
                        .accessibilityAddTraits(.isHeader)
                        .listRowBackground(Color.clear)
                }
                ForEach(Changelog.releases, id: \.version) { release in
                    Section(release.version) {
                        ForEach(release.notes, id: \.self) { Text($0) }
                    }
                }
            }
            .navigationTitle("About")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                SheetBack(label: "Close About", id: "about-close") { dismiss() }
            }
        }
    }
}

/// A short page of links, one per screen, each with a line on what's set.
struct SettingsView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    link("Playback", "settings-playback", value: model.player.defaultSpeed.speedLabel) {
                        PlaybackSettings()
                    }
                    link("Appearance", "settings-appearance",
                         value: SettingsSummary.appearance(mode: model.appearance, background: model.background, pastels: model.randomPastelDefault)) {
                        AppearanceSettings()
                    }
                    link("Downloads & Transcripts", "settings-downloads",
                         value: SettingsSummary.downloads(auto: model.autoDownloadsNewPodcasts, transcribes: model.autoTranscribesDownloads)) {
                        DownloadSettings()
                    }
                    link("Library", "settings-library", value: "") { LibrarySettings { dismiss() } }
                }
                Section {
                    link("Tab Bar", "settings-tab-bar",
                         value: model.tabs.map(\.title).formatted(.list(type: .and, width: .narrow))) {
                        TabBarSettings()
                    }
                    link("Steps", "settings-steps",
                         value: SettingsSummary.steps(playing: model.thumbPiano, timbre: model.pianoTimbre, tuning: model.pianoTuning)) {
                        StepsSettings()
                    }
                }
            }
            .navigationTitle("Settings")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                // Back sits top left on every Settings screen, this one included.
                SheetBack(label: "Close Settings", id: "settings-close") { dismiss() }
            }
        }
    }

    private func link(_ title: String, _ id: String, value: String,
                      @ViewBuilder destination: () -> some View) -> some View {
        NavigationLink(destination: destination) { LabeledContent(title, value: value) }
            .accessibilityIdentifier(id)
    }
}

/// Settings › Playback.
struct PlaybackSettings: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        Form {
            Section {
                Picker("Speed", selection: Binding(get: { model.player.defaultSpeed }, set: { model.setDefaultSpeed($0) })) {
                    ForEach(PlaybackRules.speeds, id: \.self) { Text($0.speedLabel).tag($0) }
                }
                .accessibilityIdentifier("settings-speed")
            } footer: {
                Text("A podcast can have its own speed, in its Podcast Settings.")
            }
        }
        .navigationTitle("Playback")
    }
}

/// Settings › Appearance: what the library sits on, and how folders and
/// podcast pages look over it.
struct AppearanceSettings: View {
    @Environment(\.colorScheme) private var colorScheme
    @Environment(AppModel.self) private var model
    @State private var choosingPhoto = false
    @State private var photo: PhotosPickerItem?
    @State private var framingPhoto = false

    var body: some View {
        @Bindable var model = model
        Form {
            Section {
                Picker("Appearance", selection: $model.appearance) {
                    Text("System").tag(AppAppearance.system)
                    Text("Light").tag(AppAppearance.light)
                    Text("Dark").tag(AppAppearance.dark)
                }
                .pickerStyle(.segmented)
                .accessibilityIdentifier("settings-color-scheme")
                // Photo takes effect once a photo is kept, so cancelling the picker changes nothing.
                Picker("Background", selection: Binding(get: { model.background }, set: { choice in
                    if choice == .photo && !model.backgroundPhoto.exists { choosingPhoto = true } else { model.background = choice }
                })) {
                    ForEach(Background.allCases, id: \.self) { Text($0.name).tag($0) }
                }
                .accessibilityIdentifier("settings-background")
                if model.background == .photo {
                    Button("Choose Photo", systemImage: "photo") { choosingPhoto = true }
                    Button("Position Photo", systemImage: "crop") { framingPhoto = true }
                }
                if model.background != .none {
                    LabeledContent(colorScheme == .light ? "Fade" : "Dim") {
                        Slider(value: Binding(get: { model.backgroundLook.dim },
                                              set: { model.backgroundLook = BackgroundLook(dim: $0, blur: model.backgroundLook.blur) }),
                               in: BackgroundLook.dims) { editing in if !editing { model.keepBackgroundLook() } }
                            .accessibilityIdentifier("settings-dim")
                            .accessibilityValue("\(Int((model.backgroundLook.dim * 100).rounded()))%")
                    }
                }
                LabeledContent("Folders") {
                    Slider(value: $model.folderOpacity, in: Library.folderOpacities) { editing in
                        if !editing { model.keepFolderOpacity() }
                    }
                    .accessibilityIdentifier("settings-folder-opacity")
                    .accessibilityValue("\(Int((model.folderOpacity * 100).rounded()))% opaque")
                }
                if model.background == .photo {
                    LabeledContent("Blur") {
                        Slider(value: Binding(get: { model.backgroundLook.blur },
                                              set: { model.backgroundLook = BackgroundLook(dim: model.backgroundLook.dim, blur: $0) }),
                               in: BackgroundLook.blurs) { editing in if !editing { model.keepBackgroundLook() } }
                            .accessibilityIdentifier("settings-blur")
                            .accessibilityValue("\(Int(model.backgroundLook.blur.rounded())) points")
                    }
                }
                Toggle(isOn: Binding(
                    get: { model.randomPastelDefault },
                    set: { model.setRandomPastelDefault($0) }
                )) {
                    Text("Random Pastel Backgrounds")
                    Text("For podcast pages. Override in Podcast Settings.")
                }
                .accessibilityIdentifier("settings-random-pastels")
            }
        }
        .fullScreenCover(isPresented: $framingPhoto) { PhotoFramer() }
        .photosPicker(isPresented: $choosingPhoto, selection: $photo, matching: .images)
        .onChange(of: photo) { _, item in
            guard let item else { return }
            Task {
                if let picked = try? await item.loadTransferable(type: Data.self),
                   let data = await PhotoBackground.keepable(picked) {
                    model.setBackgroundPhoto(data)
                } else {
                    model.errorMessage = "Couldn't load that photo."
                }
                photo = nil
            }
        }
        .navigationTitle("Appearance")
    }
}

/// Settings › Downloads & Transcripts.
struct DownloadSettings: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        @Bindable var model = model
        Form {
            Section {
                Toggle("Auto-download new podcasts", isOn: $model.autoDownloadsNewPodcasts)
                Toggle("Delete downloads once played", isOn: $model.deletesPlayedDownloads)
                Toggle("Transcribe downloads", isOn: $model.autoTranscribesDownloads)
                    .accessibilityIdentifier("settings-auto-transcribe")
            } footer: {
                Text("Each podcast can choose otherwise in its Podcast Settings.")
            }
            Section {
                Toggle("Delete transcripts with downloads", isOn: $model.deletesTranscriptsWithDownloads)
            }
        }
        .navigationTitle("Downloads & Transcripts")
    }
}

/// Settings › Library: OPML in and out, and the backup.
struct LibrarySettings: View {
    @Environment(AppModel.self) private var model
    /// Closes Settings, not just this screen.
    let done: () -> Void
    @State private var importing = false
    @State private var export: URL?
    @State private var backup: URL?
    /// A picked backup, until it's known whether it replaces the settings.
    @State private var asking: Data?

    var body: some View {
        Form {
            Section {
                Button("Import OPML", systemImage: "square.and.arrow.down") {
                    if let data = model.demoBackup { picked(data) } else { importing = true }
                }
                if let file = export {
                    ShareLink(item: file) { Label("Export OPML", systemImage: "square.and.arrow.up") }
                }
            }
            Section {
                if let file = backup {
                    ShareLink(item: file) { Label("Back Up", systemImage: "externaldrive") }
                }
            } footer: {
                Text("Adds your listening history, Up Next, playlists and settings to the export. Leaves out songs, downloads, transcripts and your background photo. To restore, use Import OPML.")
            }
        }
        .task {
            export = model.exportOPML()
            backup = model.exportBackup()
        }
        .fileImporter(isPresented: $importing, allowedContentTypes: LibraryView.opmlTypes) { result in
            guard case .success(let url) = result else { return }
            if let data = model.readImport(url) { picked(data) } else { done() }
        }
        .alert("Replace your settings?", isPresented: Binding(get: { asking != nil }, set: { if !$0 { asking = nil } }),
               presenting: asking) { data in
            Button("Replace Settings") { restore(data, replacingSettings: true) }
            Button("Keep My Settings") { restore(data, replacingSettings: false) }
            Button("Cancel", role: .cancel) {}
        } message: { _ in
            Text("This backup has its own. Either way, it adds what's missing from your podcasts, history and playlists.")
        }
        .navigationTitle("Library")
    }

    private func picked(_ data: Data) {
        if model.asksBeforeImporting(data) { asking = data } else { restore(data, replacingSettings: true) }
    }

    private func restore(_ data: Data, replacingSettings: Bool) {
        Task { await model.importOPML(data, replacingSettings: replacingSettings) }
        done()
    }
}

/// The Steps tab's bars as an instrument: on or off, its key and sound.
struct StepsSettings: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        @Bindable var model = model
        Form {
            Section {
                Toggle("Play the Bars", isOn: $model.thumbPiano)
                    .accessibilityIdentifier("settings-thumb-piano")
                if model.thumbPiano {
                    Picker("Key", selection: Binding(get: { model.pianoTuning.key },
                                                     set: { model.pianoTuning = PianoTuning(key: $0, scale: model.pianoTuning.scale) })) {
                        ForEach(PianoTuning.keyNames.indices, id: \.self) { Text(PianoTuning.keyNames[$0]).tag($0) }
                    }
                    .accessibilityIdentifier("settings-piano-key")
                    Picker("Scale", selection: Binding(get: { model.pianoTuning.scale },
                                                       set: { model.pianoTuning = PianoTuning(key: model.pianoTuning.key, scale: $0) })) {
                        ForEach(PianoTuning.Scale.allCases, id: \.self) { Text($0.name).tag($0) }
                    }
                    .pickerStyle(.segmented)
                    .accessibilityIdentifier("settings-piano-scale")
                    Picker("Sound", selection: $model.pianoTimbre) {
                        ForEach(PluckSynth.Timbre.allCases, id: \.self) { Text($0.name).tag($0) }
                    }
                    .accessibilityIdentifier("settings-piano-sound")
                }
            } footer: {
                Text("Touch or drag across the week's bars to play them. Like a balafon's keys, the longer the bar, the lower its note: your busiest day is the key's first note.")
            }
        }
        .navigationTitle("Steps")
    }
}

/// Which tabs the bar holds, and their order. Always editing, so each row
/// has a handle to drag by and its switch still flips.
struct TabBarSettings: View {
    @Environment(AppModel.self) private var model

    var body: some View {
        List {
            Section {
                ForEach(model.tabOrder) { tab in
                    Group {
                        if tab.isOptional {
                            Toggle(tab.title, systemImage: tab.systemImage, isOn: Binding(
                                get: { model.tabs.contains(tab) },
                                set: { model.setTab(tab, shown: $0) }
                            ))
                        } else {
                            Label(tab.title, systemImage: tab.systemImage)
                        }
                    }
                    .accessibilityIdentifier("settings-tab-\(tab.rawValue)")
                }
                .onMove { model.moveTabs($0, to: $1) }
            } footer: {
                Text("Drag to reorder. Hidden tabs are in the Podcasts menu. Keep only Podcasts to hide the tab bar.")
            }
            if model.tabs.contains(.music) {
                Section("Music") {
                    if let catalog = model.music.catalog {
                        Text(catalog.songs.count == 1 ? "1 song available" : "\(catalog.songs.count.formatted()) songs available")
                            .accessibilityIdentifier("settings-music-count")
                    } else if model.music.loading {
                        Text("Reading music…")
                    } else if model.music.readFailed {
                        Text("Open Music to retry loading your library.")
                    } else {
                        Text("Open Music to allow library access.")
                    }
                }
            }
        }
        .environment(\.editMode, .constant(.active))
        .navigationTitle("Tab Bar")
    }
}
