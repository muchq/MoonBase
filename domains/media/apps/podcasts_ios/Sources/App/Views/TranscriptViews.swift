import PodcastKit
import SwiftUI

/// An episode's transcript, following playback while it's the current
/// episode. Tapping a line plays from there.
struct TranscriptView: View {
    @Environment(AppModel.self) private var model
    let episode: Episode
    @State private var attempt = 0
    @State private var state = LoadState.loading
    /// The download being transcribed. The run is the app's: leaving the
    /// screen stops only the waiting.
    @State private var transcribing: URL?

    private enum LoadState {
        case loading, missing, transcribing, failed(String), loaded(Transcript)
    }

    var body: some View {
        // A ZStack, not a Group: a Group would hand `.task` to each case and
        // load again on every change of state.
        ZStack {
            switch state {
            case .loading:
                ProgressView("Loading transcript…")
            case .missing:
                Missing(offer: model.transcribeOffer(for: episode)) { file in
                    transcribing = file
                    state = .transcribing
                }
            case .transcribing:
                let progress = model.transcriptions.progress[episode.id] ?? .transcribing(nil)
                if let fraction = progress.fraction, let percent = progress.percent {
                    ProgressView(value: fraction) {
                        Text(progress.label)
                    } currentValueLabel: {
                        Text(percent)
                    }
                    .padding(.horizontal, 40)
                } else {
                    ProgressView(progress.label)
                }
            case .failed(let message):
                ContentUnavailableView {
                    Label("Couldn't Load the Transcript", systemImage: "exclamationmark.circle")
                } description: {
                    Text(message)
                } actions: {
                    Button("Try Again") {
                        transcribing = nil
                        attempt += 1
                    }
                }
            case .loaded(let transcript):
                // Position isn't observable; ticking is how the highlight
                // moves, and only while this episode plays.
                let playing = model.player.isPlaying && model.player.current?.id == episode.id
                TimelineView(.animation(minimumInterval: 0.5, paused: !playing)) { _ in
                    CueList(transcript: transcript, current: model.player.cueIndex(in: transcript)) {
                        model.play(episode, from: $0.start)
                    }
                }
                .safeAreaInset(edge: .bottom) {
                    if transcript.source == .onDevice {
                        Text("Transcribed on this iPhone").font(.footnote).foregroundStyle(.secondary).padding(8)
                    }
                }
            }
        }
        .navigationTitle("Transcript")
        .navigationBarTitleDisplayMode(.inline)
        .task(id: attempt) {
            state = .loading
            // Left mid-run and come back: the run is still going.
            if let run = model.transcriptions.run(for: episode.id) {
                state = .transcribing
                await finish(run)
                return
            }
            do {
                state = try await model.transcripts.load(episode).map(LoadState.loaded) ?? .missing
            } catch {
                state = .failed(error.localizedDescription)
            }
        }
        .task(id: transcribing) {
            guard let file = transcribing else { return }
            await finish(model.transcribe(episode, file: file))
        }
    }

    private func finish(_ run: Task<Transcript?, Error>) async {
        do {
            state = try await run.value.map(LoadState.loaded) ?? .failed("No speech was heard.")
        } catch is CancellationError {
        } catch {
            state = .failed(error.localizedDescription)
        }
    }
}

/// No publisher transcript: one can be made on this iPhone from the
/// download, only when asked, since most are never read.
private struct Missing: View {
    let offer: TranscribeOffer
    let transcribe: (URL) -> Void

    var body: some View {
        ContentUnavailableView {
            Label("No Transcript", systemImage: "text.quote")
        } description: {
            Text(offer == .download ? "The publisher doesn't provide one. Download the episode to transcribe it on this iPhone."
                                    : "The publisher doesn't provide one.")
        } actions: {
            if case .transcribe(let file) = offer {
                Button("Transcribe on This iPhone") { transcribe(file) }.buttonStyle(.borderedProminent)
            }
        }
    }
}

/// Keeps the current line in view until the reader scrolls away; tapping a
/// line or Follow Along picks it up again.
private struct CueList: View {
    let transcript: Transcript
    let current: Int?
    let play: (Cue) -> Void
    @State private var following = true

    var body: some View {
        ScrollViewReader { proxy in
            List(transcript.cues.indices, id: \.self) { index in
                let cue = transcript.cues[index]
                Button {
                    following = true
                    play(cue)
                } label: {
                    CueRow(cue: cue, isCurrent: index == current)
                }
                .buttonStyle(.plain)
                .listRowBackground(index == current ? Color.accentColor.opacity(0.12) : Color.clear)
            }
            .listStyle(.plain)
            .onScrollPhaseChange { _, phase in
                if phase == .interacting { following = false }
            }
            // Initial too: opened mid-episode, it starts at the current line.
            .onChange(of: current, initial: true) { old, index in
                guard following, let index else { return }
                if old == index {
                    proxy.scrollTo(index, anchor: .center)
                } else {
                    withAnimation { proxy.scrollTo(index, anchor: .center) }
                }
            }
            .overlay(alignment: .bottom) {
                if !following, let current {
                    Button("Follow Along", systemImage: "text.line.first.and.arrowtriangle.forward") {
                        following = true
                        withAnimation { proxy.scrollTo(current, anchor: .center) }
                    }
                    .buttonStyle(.borderedProminent)
                    .padding()
                }
            }
        }
    }
}

private struct CueRow: View {
    let cue: Cue
    let isCurrent: Bool

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            Text(Clock.format(cue.start))
                .font(.caption.monospacedDigit())
                .foregroundStyle(.secondary)
            VStack(alignment: .leading, spacing: 2) {
                if let speaker = cue.speaker {
                    Text(speaker).font(.caption.bold()).foregroundStyle(.secondary)
                }
                Text(cue.text).fontWeight(isCurrent ? .semibold : .regular)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .contentShape(Rectangle())
    }
}

/// What was said, across every stored transcript or one podcast's. Results
/// are episodes: the episode opens, and each line under it plays from there.
struct TranscriptSearchView: View {
    @Environment(AppModel.self) private var model
    var podcast: Podcast?
    @State private var query = ""
    @State private var found: [EpisodeMatches] = []
    /// Never let a tap start playback from a previous query.
    @State private var searched = ""
    @State private var opened: Episode?

    var body: some View {
        List {
            Group {
                if query.isEmpty {
                    Text("Search what was said in episodes with transcripts.").foregroundStyle(.secondary)
                } else if searched != query {
                    ProgressView("Searching transcripts…")
                } else if found.isEmpty {
                    Text("No matches.").foregroundStyle(.secondary)
                }
            }
            .rowsOverBackground()
            ForEach(query.isEmpty || searched != query ? [] : found, id: \.episodeID) { matches in
                // A row, not a section header: headers draw their text greyed.
                Section {
                    Button { opened = model.episode(id: matches.episodeID) } label: { EpisodeMatchesHeader(matches: matches) }
                        .buttonStyle(.plain)
                        .accessibilityIdentifier("transcript-episode")
                        .accessibilityHint("Opens episode details")
                        .listRowSeparator(.hidden)
                    ForEach(matches.lines, id: \.self) { hit in
                        Button { model.play(hit) } label: { TranscriptLine(hit: hit) }
                            .buttonStyle(.plain)
                            .accessibilityHint("Plays from this line")
                    }
                }
                .rowsOverBackground()
            }
        }
        .listStyle(.plain)
        .tabBackground()
        .navigationTitle(podcast == nil ? "Transcripts" : "Search Transcripts")
        .searchable(text: $query, placement: .navigationBarDrawer(displayMode: .always),
                    prompt: podcast.map { "Words from \($0.title)" } ?? "Words from an episode")
        .autocorrectionDisabled()
        .task(id: query) {
            // Typing cancels the previous task, so this is the debounce.
            do { try await Task.sleep(for: .milliseconds(200)) } catch { return }
            let results = await model.searchTranscripts(query, podcastID: podcast?.id)
            guard !Task.isCancelled else { return }
            found = results
            searched = query
        }
        .episodeSheet($opened)
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

private struct EpisodeMatchesHeader: View {
    @Environment(AppModel.self) private var model
    let matches: EpisodeMatches

    var body: some View {
        HStack(spacing: 12) {
            Artwork(url: model.podcast(id: matches.podcastID)?.artworkURL, size: 44)
            VStack(alignment: .leading, spacing: 2) {
                Text(matches.episodeTitle).font(.headline).foregroundStyle(.primary).lineLimit(2)
                Text("\(matches.podcastTitle) · \(matches.count == 1 ? "1 match" : "\(matches.count) matches")")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .lineLimit(1)
            }
            Spacer(minLength: 0)
            Image(systemName: "chevron.right").font(.caption).foregroundStyle(.tertiary)
        }
        .contentShape(Rectangle())
        .accessibilityElement(children: .combine)
    }
}

private struct TranscriptLine: View {
    let hit: TranscriptHit

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            Text(Clock.format(hit.start)).font(.caption.monospacedDigit()).foregroundStyle(.secondary)
            Text(hit.text).lineLimit(3)
        }
        // Under the episode's title, past its artwork.
        .padding(.leading, 56)
        .frame(maxWidth: .infinity, alignment: .leading)
        .contentShape(Rectangle())
    }
}
