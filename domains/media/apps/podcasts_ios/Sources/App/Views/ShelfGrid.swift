import PodcastKit
import SwiftUI

enum LibraryLayout: String {
    case list, grid
}

/// The library or a folder as cover art, three across. Reordering is the
/// list's; a grid is for finding a show at a glance.
struct ShelfGrid: View {
    @Environment(AppModel.self) private var model
    let rows: [Shelf.Row]
    var rename: (Folder) -> Void = { _ in }
    var delete: (Folder) -> Void = { _ in }

    private let columns = Array(repeating: GridItem(.flexible(), spacing: 12), count: 3)

    var body: some View {
        let _ = model.redraws
        LazyVGrid(columns: columns, spacing: 12) {
            ForEach(rows) { row in
                switch row {
                case .folder(let entry):
                    NavigationLink(value: FolderRoute(id: entry.id)) { FolderTile(entry: entry) }
                        .contextMenu {
                            Button("Rename", systemImage: "pencil") { rename(entry.folder) }
                            Button("Delete Folder", systemImage: "trash", role: .destructive) { delete(entry.folder) }
                        }
                case .podcast(let podcast):
                    NavigationLink(value: podcast.id) { Artwork(url: podcast.artworkURL) }
                        .accessibilityLabel(podcast.title)
                        .contextMenu { PodcastActions(podcast: podcast) }
                }
            }
        }
        .buttonStyle(.plain)
        .padding(.horizontal)
    }
}

/// A folder's first four covers, two by two, over its name.
struct FolderTile: View {
    let entry: Shelf.Entry

    var body: some View {
        RoundedRectangle(cornerRadius: 12)
            .fill(.quaternary)
            .aspectRatio(1, contentMode: .fit)
            .overlay {
                VStack(spacing: 6) {
                    // The covers take a square of what the name leaves, so all of it fits the tile.
                    Grid(horizontalSpacing: 6, verticalSpacing: 6) {
                        GridRow { cover(0); cover(1) }
                        GridRow { cover(2); cover(3) }
                    }
                    .aspectRatio(1, contentMode: .fit)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                    Text(entry.folder.name).font(.caption.weight(.semibold)).lineLimit(1)
                }
                .padding(10)
            }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel("\(entry.folder.name), folder, \(entry.podcasts.count) podcasts")
    }

    @ViewBuilder private func cover(_ slot: Int) -> some View {
        if slot < entry.cover.count {
            Artwork(url: entry.cover[slot].artworkURL)
        } else {
            Color.clear.aspectRatio(1, contentMode: .fit)
        }
    }
}
