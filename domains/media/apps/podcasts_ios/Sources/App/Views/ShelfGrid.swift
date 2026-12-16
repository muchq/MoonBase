import PodcastKit
import SwiftUI
import UIKit

enum LibraryLayout: String {
    case list, grid
}

/// The library or a folder as cover art, three across. A lifted tile drags
/// to a new place; VoiceOver moves it a place at a time.
struct ShelfGrid: View {
    @Environment(AppModel.self) private var model
    let rows: [Shelf.Row]
    /// The first row takes the second's place.
    let move: (String, String) -> Void
    var rename: (Folder) -> Void = { _ in }
    var delete: (Folder) -> Void = { _ in }
    /// What dropping the first row on the second does, if it can go in.
    var file: (String, String) -> (() -> Void)? = { _, _ in nil }

    private let columns = Array(repeating: GridItem(.flexible(), spacing: 12), count: 3)

    /// Every tile's last frame, and which tiles are on screen: a pushed page
    /// takes every tile off screen without moving one.
    @State private var frames: [String: CGRect] = [:]
    @State private var shown: Set<String> = []
    /// The tile a drag carries; its place in the grid stays empty.
    @State private var lifted: String?
    /// The tile a drop now would put the dragged one into.
    @State private var filing: String?

    var body: some View {
        let _ = model.redraws
        LazyVGrid(columns: columns, spacing: 12) {
            ForEach(rows) { row in
                tile(row)
                    .opacity(row.id == lifted ? 0 : 1)
                    .scaleEffect(row.id == filing ? 1.1 : 1)
                    .animation(.snappy, value: filing)
                    .onGeometryChange(for: CGRect.self, of: { $0.frame(in: .named(ShelfMenus.space)) }) { frames[row.id] = $0 }
                    .onAppear { shown.insert(row.id) }
                    .onDisappear { shown.remove(row.id) }
            }
        }
        .coordinateSpace(.named(ShelfMenus.space))
        .background { ShelfMenus(frames: frames.filter { shown.contains($0.key) }, menu: { menu(for: $0, later: $1) },
                                          move: { id, target in withAnimation { move(id, target) } },
                                          lifted: { lifted = $0 }, file: file, filing: { filing = $0 }) }
        .buttonStyle(.plain)
        .padding(.horizontal)
    }

    /// The long-press menu's actions are VoiceOver's too: UIKit's menu on the
    /// scroll view isn't on the tile.
    @ViewBuilder private func tile(_ row: Shelf.Row) -> some View {
        switch row {
        case .folder(let entry):
            NavigationLink(value: FolderRoute(id: entry.id)) { FolderTile(entry: entry) }
                .accessibilityActions {
                    Button("Rename") { rename(entry.folder) }
                    Button("Delete Folder") { delete(entry.folder) }
                    moves(row)
                }
        case .podcast(let podcast):
            NavigationLink(value: podcast.id) { Artwork(url: podcast.artworkURL) }
                .accessibilityLabel(podcast.title)
                .accessibilityActions {
                    ForEach(model.folders.filter { $0.id != podcast.folderID }) { folder in
                        Button("Move to \(folder.name)") { model.move(podcast, to: folder.id) }
                    }
                    Button("New Folder…") { model.requestNewFolder(for: podcast) }
                    if podcast.folderID != nil {
                        Button("Remove from Folder") { model.move(podcast, to: nil) }
                    }
                    Button("Unsubscribe") { model.unsubscribing = podcast }
                    moves(row)
                }
        }
    }

    @ViewBuilder private func moves(_ row: Shelf.Row) -> some View {
        let neighbours = rows.neighbours(of: row.id)
        if let earlier = neighbours.earlier {
            Button("Move Earlier") { move(row.id, earlier) }
        }
        if let later = neighbours.later {
            Button("Move Later") { move(row.id, later) }
        }
    }

    private func menu(for id: String, later: @escaping ShelfMenus.Later) -> UIMenu? {
        switch rows.first(where: { $0.id == id }) {
        case .folder(let entry):
            UIMenu(children: [
                UIAction(title: "Rename", image: UIImage(systemName: "pencil")) { _ in later { rename(entry.folder) } },
                UIAction(title: "Delete Folder", image: UIImage(systemName: "trash"), attributes: .destructive) { _ in
                    later { delete(entry.folder) }
                },
            ])
        case .podcast(let podcast):
            PodcastActions.menu(for: podcast, model: model, later: later)
        case nil:
            nil
        }
    }
}

/// A folder's first four covers, two by two, over its name.
struct FolderTile: View {
    @Environment(AppModel.self) private var model
    let entry: Shelf.Entry

    var body: some View {
        RoundedRectangle(cornerRadius: 12)
            .fill(.quaternary.opacity(model.folderOpacity))
            // The outline stays however clear the fill, so the grid keeps its shape.
            .overlay(RoundedRectangle(cornerRadius: 12).strokeBorder(.secondary, lineWidth: 1))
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
