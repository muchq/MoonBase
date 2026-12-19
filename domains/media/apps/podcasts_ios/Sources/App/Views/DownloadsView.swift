import PodcastKit
import SwiftUI

struct DownloadsView: View {
    @Environment(AppModel.self) private var model
    @State private var opened: Episode?

    static let caps: [Int64] = [1, 2, 5, 10, 20].map { $0 * 1_000_000_000 }

    var body: some View {
        let _ = model.revision
        let _ = model.downloads.changes
        let pending = model.pendingDownloads()
        let downloaded = model.downloadedEpisodes()
        List {
            Section {
                LabeledContent("Using", value: Self.bytes(model.downloadBytes()))
                Picker("Keep at Most", selection: Binding(
                    get: { model.storageCap },
                    set: { model.storageCap = $0 }
                )) {
                    Text("No Limit").tag(Int64?.none)
                    ForEach(Self.caps, id: \.self) { Text(Self.bytes($0)).tag(Int64?.some($0)) }
                }
            } footer: {
                Text("Over the limit, played episodes are removed first, then the oldest. The episode that's playing is kept.")
            }
            .rowsOverBackground()
            if !pending.isEmpty {
                Section("Downloading") {
                    ForEach(pending) { episode in EpisodeButton(episode: episode) { opened = episode } }
                }
                .rowsOverBackground()
            }
            if !downloaded.isEmpty {
                Section("Downloaded") {
                    ForEach(downloaded) { episode in EpisodeButton(episode: episode) { opened = episode } }
                }
                .rowsOverBackground()
            } else if pending.isEmpty {
                ContentUnavailableView("No Downloads", systemImage: "arrow.down.circle",
                                       description: Text("Open an episode and tap Download to listen offline."))
                    .rowsOverBackground()
            }
        }
        .tabBackground()
        .episodeSheet($opened)
        .navigationTitle("Downloads")
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }

    static func bytes(_ count: Int64) -> String {
        ByteCountFormatter.string(fromByteCount: count, countStyle: .file)
    }
}
