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
                VStack(spacing: 12) {
                    AppIconImage(size: 96)
                    Text("TippyCasts").font(.title.bold())
                    Text(AppInfo.version(Bundle.main.infoDictionary ?? [:]))
                        .foregroundStyle(.secondary)
                        .accessibilityIdentifier("about-version")
                }
                .frame(maxWidth: .infinity)
                .listRowBackground(Color.clear)
                ForEach(Changelog.releases, id: \.version) { release in
                    Section(release.version) {
                        ForEach(release.notes, id: \.self) { Text($0) }
                    }
                }
            }
            .navigationTitle("About")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } }
            }
        }
    }
}

/// A short page of links, one per screen, each with a line on what's set.
struct SettingsView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @State private var showingAbout = false

    var body: some View {
        NavigationStack {
            Form {
                Section {
                    link("Playback", "settings-playback", value: model.player.defaultSpeed.speedLabel) {
                        PlaybackSettings { dismiss() }
                    }
                    link("Appearance", "settings-appearance",
                         value: SettingsSummary.appearance(background: model.background, pastels: model.randomPastelDefault)) {
                        AppearanceSettings { dismiss() }
                    }
                    link("Downloads & Transcripts", "settings-downloads",
                         value: SettingsSummary.downloads(auto: model.autoDownloadsNewPodcasts, transcribes: model.autoTranscribesDownloads)) {
                        DownloadSettings { dismiss() }
                    }
                    link("Library", "settings-library", value: "") { LibrarySettings { dismiss() } }
                }
                Section {
                    link("Tab Bar", "settings-tab-bar",
                         value: model.tabs.map(\.title).formatted(.list(type: .and, width: .narrow))) {
                        TabBarSettings { dismiss() }
                    }
                    link("Steps", "settings-steps",
                         value: SettingsSummary.steps(playing: model.thumbPiano, timbre: model.pianoTimbre, tuning: model.pianoTuning)) {
                        StepsSettings { dismiss() }
                    }
                }
            }
            .navigationTitle("Settings")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarLeading) {
                    Button("About") { showingAbout = true }
                }
                ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } }
            }
            .sheet(isPresented: $showingAbout) { AboutView() }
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
    /// Closes Settings, not just this screen.
    let done: () -> Void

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
        .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done", action: done) } }
    }
}

/// Settings › Appearance: what the library sits on, and how folders and
/// podcast pages look over it.
struct AppearanceSettings: View {
    @Environment(AppModel.self) private var model
    /// Closes Settings, not just this screen.
    let done: () -> Void
    @State private var choosingPhoto = false
    @State private var photo: PhotosPickerItem?
    @State private var framingPhoto = false

    var body: some View {
        @Bindable var model = model
        Form {
            Section {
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
                    LabeledContent("Dim") {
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
        .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done", action: done) } }
    }
}

/// Settings › Downloads & Transcripts.
struct DownloadSettings: View {
    @Environment(AppModel.self) private var model
    /// Closes Settings, not just this screen.
    let done: () -> Void

    var body: some View {
        @Bindable var model = model
        Form {
            Section {
                Toggle("Auto-download new podcasts", isOn: $model.autoDownloadsNewPodcasts)
                Toggle("Delete downloads once played", isOn: $model.deletesPlayedDownloads)
                Toggle("Transcribe downloads", isOn: $model.autoTranscribesDownloads)
                    .accessibilityIdentifier("settings-auto-transcribe")
                Toggle("Delete transcripts with downloads", isOn: $model.deletesTranscriptsWithDownloads)
            } footer: {
                Text("A podcast you add downloads its latest episode, then each new one; podcasts you have keep their own switch. Played downloads go once you move on, unless you downloaded them after playing. With Transcribe downloads on, a download without its publisher's transcript is transcribed on your iPhone, one at a time, outside Low Power Mode. A podcast can choose otherwise for either in its Podcast Settings. Transcripts made on your iPhone can't be made again without the download.")
            }
        }
        .navigationTitle("Downloads & Transcripts")
        .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done", action: done) } }
    }
}

/// Settings › Library: OPML in and out.
struct LibrarySettings: View {
    @Environment(AppModel.self) private var model
    /// Closes Settings, not just this screen.
    let done: () -> Void
    @State private var importing = false
    @State private var export: URL?

    var body: some View {
        Form {
            Section {
                Button("Import OPML", systemImage: "square.and.arrow.down") { importing = true }
                if let file = export {
                    ShareLink(item: file) { Label("Export OPML", systemImage: "square.and.arrow.up") }
                }
            }
        }
        .task { export = model.exportOPML() }
        .fileImporter(isPresented: $importing, allowedContentTypes: LibraryView.opmlTypes) { result in
            guard case .success(let url) = result else { return }
            Task { await model.importOPML(from: url) }
            done()
        }
        .navigationTitle("Library")
        .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done", action: done) } }
    }
}

/// The Steps tab's bars as an instrument: on or off, its key and sound.
struct StepsSettings: View {
    @Environment(AppModel.self) private var model
    /// Closes Settings, not just this screen.
    let done: () -> Void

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
        .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done", action: done) } }
    }
}

/// Which tabs the bar holds, and their order. Always editing, so each row
/// has a handle to drag by and its switch still flips.
struct TabBarSettings: View {
    @Environment(AppModel.self) private var model
    /// Closes Settings, not just this screen.
    let done: () -> Void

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
        .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done", action: done) } }
    }
}
