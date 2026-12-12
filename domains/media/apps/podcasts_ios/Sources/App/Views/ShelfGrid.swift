import PodcastKit
import SwiftUI

enum LibraryLayout: String {
    case list, grid
}

/// The library or a folder as cover art, three across. Reordering is the
/// list's; a grid is for finding a show at a glance.
struct ShelfGrid: View {
    let rows: [Shelf.Row]
    var rename: (Folder) -> Void = { _ in }
    var delete: (Folder) -> Void = { _ in }

    private let columns = Array(repeating: GridItem(.flexible(), spacing: 12), count: 3)

    var body: some View {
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

    private let columns = Array(repeating: GridItem(.flexible(), spacing: 6), count: 2)

    var body: some View {
        RoundedRectangle(cornerRadius: 12)
            .fill(.quaternary)
            .aspectRatio(1, contentMode: .fit)
            .overlay {
                VStack(spacing: 6) {
                    LazyVGrid(columns: columns, spacing: 6) {
                        ForEach(0..<4, id: \.self) { slot in
                            if slot < entry.cover.count {
                                Artwork(url: entry.cover[slot].artworkURL)
                            } else {
                                Color.clear.aspectRatio(1, contentMode: .fit)
                            }
                        }
                    }
                    Text(entry.folder.name).font(.caption.weight(.semibold)).lineLimit(1)
                }
                .padding(10)
            }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel("\(entry.folder.name), folder, \(entry.podcasts.count) podcasts")
    }
}
