import PodcastKit
import SwiftUI

/// A capsule over the bottom of the screens that inset it, while an
/// episode is loaded.
struct MiniPlayer: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dynamicTypeSize) private var typeSize
    @State private var expanded = false
    /// Play stays the biggest control as text grows.
    @ScaledMetric(relativeTo: .title3) private var playSize: CGFloat = 40

    var body: some View {
        if let item = model.queuedSound.current {
            QueuedSoundBar(item: item, sound: model.queuedSound)
        } else if let song = model.music.current {
            MusicBar(music: model.music, song: song)
        } else if let episode = model.player.current {
            HStack(spacing: 4) {
                if !typeSize.isAccessibilitySize {
                    Artwork(url: episode.artworkURL ?? model.podcast(id: episode.podcastID)?.artworkURL, size: 44)
                        .padding(.trailing, 6)
                }
                VStack(alignment: .leading, spacing: 6) {
                    Text(episode.title).font(.subheadline.weight(.semibold)).lineLimit(1)
                        .accessibilityIdentifier("mini-player-title")
                        .accessibilityAction(named: "Open Player") { expanded = true }
                    // Position isn't observable; ticking is how the bar moves.
                    TimelineView(.periodic(from: .now, by: 1)) { _ in progress }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .contentShape(Rectangle())
                Button { model.skip(by: -NowPlaying.skipBack) } label: {
                    Image(systemName: "gobackward.15").font(.title3)
                        .frame(minWidth: 44, minHeight: 44).contentShape(Rectangle())
                }
                .accessibilityLabel("Skip Back")
                Button { model.togglePlayPause() } label: {
                    Image(systemName: model.player.isPlaying ? "pause.circle.fill" : "play.circle.fill")
                        .font(.system(size: min(playSize, 52)))
                        .frame(minWidth: 44, minHeight: 44).contentShape(Rectangle())
                }
                .accessibilityLabel(model.player.isPlaying ? "Pause" : "Play")
                Button { model.skip(by: NowPlaying.skipForward) } label: {
                    Image(systemName: "goforward.30").font(.title3)
                        .frame(minWidth: 44, minHeight: 44).contentShape(Rectangle())
                }
                .accessibilityLabel("Skip Forward")
            }
            .dynamicTypeSize(...DynamicTypeSize.accessibility1)
            .buttonStyle(.plain)
            .padding(.leading, 8)
            .padding(.trailing, 12)
            .padding(.vertical, 8)
            .contentShape(Capsule())
            .onTapGesture { expanded = true }
            .glassEffect(.regular.interactive(), in: .capsule)
            .padding(.horizontal)
            .padding(.bottom, 4)
            .sheet(isPresented: $expanded) { PlayerView().coversLibrary() }
        }
    }

    @ViewBuilder private var progress: some View {
        let position = model.player.position
        let duration = model.player.duration
        HStack(spacing: 8) {
            ProgressView(value: Clock.progress(position: position, duration: duration))
                .frame(maxWidth: 120)
            if let duration, !typeSize.isAccessibilitySize {
                Text("-" + Clock.format(duration - position))
                    .font(.caption.monospacedDigit())
                    .lineLimit(1)
                    .fixedSize()
                    .foregroundStyle(.secondary)
            }
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(Clock.remaining(position: position, duration: duration) ?? Clock.format(position) + " elapsed")
    }
}

struct PlayerView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dynamicTypeSize) private var typeSize
    @State private var scrubbing: TimeInterval?
    @State private var showingTranscript = false
    @State private var showingUpNext = false

    var body: some View {
        if let episode = model.player.current {
            ScrollView {
                player(episode)
            }
            .scrollBounceBehavior(.basedOnSize)
            .defaultScrollAnchor(.center, for: .alignment)
            .presentationDragIndicator(.visible)
            .sheet(isPresented: $showingTranscript) {
                NavigationStack { TranscriptView(episode: episode) }
                    .presentationDragIndicator(.visible)
            }
            .sheet(isPresented: $showingUpNext) {
                NavigationStack { UpNextView() }
                    .presentationDragIndicator(.visible)
            }
        }
    }

    private func player(_ episode: Episode) -> some View {
        VStack(spacing: 20) {
            Artwork(url: episode.artworkURL ?? model.podcast(id: episode.podcastID)?.artworkURL,
                    size: typeSize.isAccessibilitySize ? 132 : 260)
            VStack(spacing: 4) {
                Text(episode.title).font(.headline).multilineTextAlignment(.center)
                if let podcast = model.podcast(id: episode.podcastID) {
                    Text(podcast.title).font(.subheadline).foregroundStyle(.secondary)
                }
            }
            TimelineView(.periodic(from: .now, by: 0.5)) { _ in
                scrubber
            }
            HStack(spacing: 32) {
                Button { model.skip(by: -NowPlaying.skipBack) } label: {
                    Image(systemName: "gobackward.15").font(.title)
                        .frame(minWidth: 44, minHeight: 44).contentShape(Rectangle())
                }
                .accessibilityLabel("Skip Back 15 Seconds")
                Button { model.togglePlayPause() } label: {
                    Image(systemName: model.player.isPlaying ? "pause.circle.fill" : "play.circle.fill")
                        .font(.system(size: 64))
                }
                .accessibilityLabel(model.player.isPlaying ? "Pause" : "Play")
                Button { model.skip(by: NowPlaying.skipForward) } label: {
                    Image(systemName: "goforward.30").font(.title)
                        .frame(minWidth: 44, minHeight: 44).contentShape(Rectangle())
                }
                .accessibilityLabel("Skip Forward 30 Seconds")
            }
            .dynamicTypeSize(...DynamicTypeSize.xxxLarge)
            ViewThatFits(in: .horizontal) {
                HStack(spacing: 12) {
                    playbackOptions
                    destinations
                }
                .fixedSize()
                VStack(spacing: 12) {
                    playbackOptions
                    destinations
                }
            }
            .buttonStyle(.bordered)
        }
        .padding()
    }

    private var playbackOptions: some View {
        HStack(spacing: 12) {
            Button { model.cycleSpeed() } label: {
                Text(model.player.speed.speedLabel).font(.headline.monospacedDigit())
            }
            .accessibilityIdentifier("player-speed")
            .accessibilityHint("Cycles through playback speeds")
            SleepTimerButton()
        }
    }

    private var destinations: some View {
        HStack(spacing: 12) {
            Button("Transcript", systemImage: "text.quote") { showingTranscript = true }
            Button("Up Next", systemImage: "list.bullet") { showingUpNext = true }
                .accessibilityIdentifier("player-up-next")
        }
        .labelStyle(.iconOnly)
    }

    @ViewBuilder private var scrubber: some View {
        let duration = model.player.duration ?? 0
        let position = scrubbing ?? model.player.position
        VStack {
            Slider(
                value: Binding(get: { min(position, max(duration, 1)) }, set: { scrubbing = $0 }),
                in: 0...max(duration, 1),
                onEditingChanged: { editing in
                    if !editing, let target = scrubbing {
                        model.seek(to: target)
                        scrubbing = nil
                    }
                }
            )
            .disabled(duration <= 0)
            .accessibilityLabel("Playback Position")
            .accessibilityValue(Clock.format(position))
            HStack {
                Text(Clock.format(position))
                Spacer()
                if duration > 0 { Text("-" + Clock.format(duration - position)) }
            }
            .font(.caption.monospacedDigit())
            .foregroundStyle(.secondary)
        }
    }
}

/// Off, a few minutes, or the end of the episode. Shows the time left.
struct SleepTimerButton: View {
    @Environment(AppModel.self) private var model

    @State private var choosing = false

    // A Button, not a Menu: a Menu ignores the bordered style its row sets.
    var body: some View {
        let timer = model.player.sleepTimer
        Button { choosing = true } label: {
            switch timer {
            case .at(let deadline):
                Label { Text(timerInterval: Date.now...max(deadline, .now), countsDown: true).monospacedDigit() } icon: { Image(systemName: "moon.zzz.fill") }
            case .endOfEpisode:
                Label("End", systemImage: "moon.zzz.fill")
            case nil:
                Label("Sleep", systemImage: "moon.zzz").labelStyle(.iconOnly)
            }
        }
        .confirmationDialog("Sleep Timer", isPresented: $choosing) {
            ForEach(SleepTimer.minutes, id: \.self) { minutes in
                Button("\(minutes) Minutes") { model.player.setSleepTimer(minutes: minutes) }
            }
            Button("End of Episode") { model.player.sleepAtEndOfEpisode() }
            if timer != nil {
                Button("Off", role: .destructive) { model.player.cancelSleepTimer() }
            }
        }
        .accessibilityIdentifier("sleep-timer")
        .accessibilityLabel("Sleep Timer")
        .accessibilityValue(Self.describe(timer))
    }

    private static func describe(_ timer: SleepTimer?) -> String {
        switch timer {
        case .at: "On"
        case .endOfEpisode: "End of Episode"
        case nil: "Off"
        }
    }
}

/// What plays after the current episode. Tap to play now; swipe to remove;
/// drag to reorder.
struct UpNextView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    /// A tab, rather than a sheet over the player.
    var inTab = false
    @State private var showingPlaylists = false
    @State private var confirmingClear = false

    var body: some View {
        let _ = model.revision
        let empty = !model.hasUpcomingItems
        List {
            if !model.music.queue.upcoming.isEmpty {
                UpcomingTracks(music: model.music)
            } else {
                PendingRows {
                    if !inTab { dismiss() }
                }
            }
        }
        .overlay {
            if empty {
                ContentUnavailableView("Nothing Up Next", systemImage: "list.bullet",
                                       description: Text("Hold an episode, song or album, or queue a mix from Sound."))
            }
        }
        .sheet(isPresented: $showingPlaylists) {
            NavigationStack {
                PlaylistLibrary {
                    showingPlaylists = false
                    if !inTab { dismiss() }
                }
                .toolbar {
                    SheetBack(label: "Close Playlists", id: "playlists-close") { showingPlaylists = false }
                }
            }
        }
        .navigationTitle("Up Next")
        .navigationBarTitleDisplayMode(.inline)
        .toolbar {
            if !inTab { SheetBack(label: "Close Up Next", id: "up-next-close") { dismiss() } }
            ToolbarItem(placement: .topBarTrailing) {
                Button("Playlists", systemImage: "music.note.list") { showingPlaylists = true }
                    .accessibilityIdentifier("mixed-playlists")
            }
            if !inTab && !empty {
                ToolbarItem(placement: .topBarTrailing) {
                    QueueOptionsMenu()
                        .accessibilityIdentifier("up-next-options")
                }
            }
            if !empty { ToolbarItem(placement: .topBarLeading) { EditButton() } }
        }
        .modifier(UpNextTabMenu(inTab: inTab, confirmingClear: $confirmingClear))
        // Over the player, it's the player that's showing.
        .safeAreaInset(edge: .bottom) { if inTab { MiniPlayer() } }
    }
}

/// As a tab, Up Next's one menu is the app menu, with Clear Up Next below.
private struct UpNextTabMenu: ViewModifier {
    let inTab: Bool
    @Binding var confirmingClear: Bool

    func body(content: Content) -> some View {
        if inTab {
            content
                .appMenu(id: "\(AppTab.upNext.rawValue)-menu", label: "\(AppTab.upNext.title) Menu") {
                    ClearUpNextButton(confirming: $confirmingClear)
                }
                .clearUpNextConfirmation($confirmingClear)
        } else {
            content
        }
    }
}

/// A sheet's queue menu. Screens in a tab put the same items in their app menu.
struct QueueOptionsMenu: View {
    @State private var confirmingClear = false

    var body: some View {
        Menu("Queue Options", systemImage: "ellipsis.circle") {
            ClearUpNextButton(confirming: $confirmingClear)
        }
        .clearUpNextConfirmation($confirmingClear)
    }
}

/// Clear Up Next, when there's something to clear; it asks first.
struct ClearUpNextButton: View {
    @Environment(AppModel.self) private var model
    @Binding var confirming: Bool

    var body: some View {
        if model.hasUpcomingItems {
            Section {
                Button("Clear Up Next", systemImage: "trash", role: .destructive) { confirming = true }
            }
        }
    }
}

extension View {
    func clearUpNextConfirmation(_ isPresented: Binding<Bool>) -> some View {
        modifier(ClearUpNextConfirmation(isPresented: isPresented))
    }
}

private struct ClearUpNextConfirmation: ViewModifier {
    @Environment(AppModel.self) private var model
    @Binding var isPresented: Bool

    func body(content: Content) -> some View {
        content.alert("Clear Up Next?", isPresented: $isPresented) {
            Button("Clear All", role: .destructive) { model.clearUpNext() }
            Button("Cancel", role: .cancel) {}
        } message: {
            Text("This removes all upcoming items. Current playback and saved playlists stay unchanged.")
        }
    }
}

struct PendingRows: View {
    @Environment(AppModel.self) private var model
    var selected: () -> Void = {}

    var body: some View {
        let _ = model.revision
        let items = model.player.pending
        ForEach(items.indices, id: \.self) { index in
            let item = items[index]
            Button {
                model.playQueued(at: index)
                selected()
            } label: {
                PlayableLabel(item: item)
            }
            .tint(.primary)
            .accessibilityIdentifier("up-next-row")
        }
        .onDelete { model.player.removeQueued(at: $0) }
        .onMove { model.player.moveUpNext(from: $0, to: $1) }
        .rowsOverBackground()
    }
}

private struct QueuedSoundBar: View {
    let item: TimedMix
    let sound: QueuedSound

    var body: some View {
        HStack {
            Image(systemName: "waveform")
            VStack(alignment: .leading) {
                Text(item.title).font(.headline).lineLimit(1)
                TimelineView(.periodic(from: .now, by: 1)) { _ in
                    Text(Clock.format(sound.remaining.rounded(.up))).monospacedDigit()
                }
            }
            Spacer()
            Button {
                if sound.isPlaying { sound.pause() } else { sound.resume() }
            } label: {
                Image(systemName: sound.isPlaying ? "pause.circle.fill" : "play.circle.fill").font(.largeTitle)
            }
            .accessibilityLabel(sound.isPlaying ? "Pause Mix" : "Resume Mix")
            .accessibilityIdentifier("queued-sound-toggle")
            Button { sound.next() } label: {
                Image(systemName: "forward.fill").frame(width: 44, height: 44)
            }
            .accessibilityLabel("Next Item")
            .accessibilityIdentifier("queued-sound-next")
        }
        .buttonStyle(.plain)
        .padding(.horizontal)
        .padding(.vertical, 8)
        .glassEffect(.regular.interactive(), in: .capsule)
        .padding(.horizontal)
        .padding(.bottom, 4)
    }
}

struct PlayableLabel: View {
    @Environment(AppModel.self) private var model
    let item: PlayableItem

    var body: some View {
        switch item {
        case let .episode(id), let .replayEpisode(id):
            if let episode = model.episode(id: id) {
                VStack(alignment: .leading, spacing: 2) {
                    Text(episode.title).font(.body).lineLimit(2)
                    if let podcast = model.podcast(id: episode.podcastID) {
                        Text(podcast.title).font(.caption).foregroundStyle(.secondary)
                    }
                }
            } else { Text("Episode unavailable") }
        case let .song(id):
            if let song = model.music.catalog?.song(id: id) {
                Label {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(song.title).lineLimit(2)
                        Text(song.artist).font(.caption).foregroundStyle(.secondary)
                    }
                } icon: { Image(systemName: "music.note") }
            } else {
                Text(model.music.loading ? "Loading song…" : "Song unavailable")
            }
        case let .sound(item):
            Label("\(item.title) · \(Clock.format(item.duration))", systemImage: "waveform")
        }
    }
}
