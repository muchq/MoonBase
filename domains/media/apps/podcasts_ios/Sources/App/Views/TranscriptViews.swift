import PodcastKit
import SwiftUI

/// An episode's transcript, following playback while it's the current
/// episode. Tapping a line plays from there.
struct TranscriptView: View {
    @Environment(AppModel.self) private var model
    let episode: Episode
    @State private var state = LoadState.loading

    private enum LoadState {
        case loading, missing, failed(String), loaded(Transcript)
    }

    var body: some View {
        // A ZStack, not a Group: a Group would hand `.task` to each case and
        // load again on every change of state.
        ZStack {
            switch state {
            case .loading:
                ProgressView()
            case .missing:
                ContentUnavailableView("No Transcript", systemImage: "text.quote",
                                       description: Text("The publisher doesn't provide one for this episode."))
            case .failed(let message):
                ContentUnavailableView("Couldn't Load the Transcript", systemImage: "wifi.exclamationmark",
                                       description: Text(message))
            case .loaded(let transcript):
                TimelineView(.periodic(from: .now, by: 0.5)) { _ in
                    CueList(transcript: transcript, current: currentCue(in: transcript)) {
                        model.play(episode, from: $0.start)
                    }
                }
            }
        }
        .navigationTitle("Transcript")
        .navigationBarTitleDisplayMode(.inline)
        .task {
            do {
                state = try await model.transcripts.load(episode).map(LoadState.loaded) ?? .missing
            } catch {
                state = .failed(error.localizedDescription)
            }
        }
    }

    private func currentCue(in transcript: Transcript) -> Int? {
        model.player.current?.id == episode.id ? transcript.cueIndex(at: model.player.position) : nil
    }
}

private struct CueList: View {
    let transcript: Transcript
    let current: Int?
    let play: (Cue) -> Void

    var body: some View {
        ScrollViewReader { proxy in
            List(transcript.cues.indices, id: \.self) { index in
                let cue = transcript.cues[index]
                Button { play(cue) } label: { CueRow(cue: cue, isCurrent: index == current) }
                    .buttonStyle(.plain)
                    .listRowBackground(index == current ? Color.accentColor.opacity(0.12) : Color.clear)
            }
            .listStyle(.plain)
            .onChange(of: current) { _, index in
                guard let index else { return }
                withAnimation { proxy.scrollTo(index, anchor: .center) }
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

/// What was said, across every stored transcript. A hit plays from its line.
struct TranscriptSearchView: View {
    @Environment(AppModel.self) private var model
    @State private var query = ""
    @State private var hits: [TranscriptHit] = []

    var body: some View {
        List {
            if hits.isEmpty {
                Text(query.isEmpty ? "Search what was said in episodes with transcripts." : "No matches.")
                    .foregroundStyle(.secondary)
            }
            ForEach(hits, id: \.self) { hit in
                Button { model.play(hit) } label: { TranscriptHitRow(hit: hit) }
                    .buttonStyle(.plain)
            }
        }
        .listStyle(.plain)
        .navigationTitle("Transcripts")
        .searchable(text: $query, placement: .navigationBarDrawer(displayMode: .always), prompt: "Words from an episode")
        .autocorrectionDisabled()
        .task(id: query) {
            // Typing cancels the previous task, so this is the debounce.
            do { try await Task.sleep(for: .milliseconds(200)) } catch { return }
            hits = model.searchTranscripts(query)
        }
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

private struct TranscriptHitRow: View {
    @Environment(AppModel.self) private var model
    let hit: TranscriptHit

    var body: some View {
        HStack(alignment: .top, spacing: 12) {
            Artwork(url: model.podcast(id: hit.podcastID)?.artworkURL, size: 44)
            VStack(alignment: .leading, spacing: 4) {
                Text(hit.text).lineLimit(3)
                Text("\(hit.podcastTitle) · \(hit.episodeTitle) · \(Clock.format(hit.start))")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .lineLimit(1)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .contentShape(Rectangle())
    }
}
