import Foundation

/// The library screen's layout: every folder, each with its podcasts, then
/// the unfiled podcasts. Podcasts keep the order they are given in.
public struct Shelf {
    public struct Entry: Identifiable {
        public var folder: Folder
        public var podcasts: [Podcast]
        public var id: Int64 { folder.id }
        /// The podcasts whose artwork a folder's grid tile shows.
        public var cover: [Podcast] { Array(podcasts.prefix(4)) }
    }

    public var folders: [Entry]
    public var unfiled: [Podcast]

    public init(folders: [Folder], podcasts: [Podcast]) {
        let known = Set(folders.map(\.id))
        let filed = Dictionary(grouping: podcasts.filter { $0.folderID != nil }) { $0.folderID! }
        self.folders = folders.map { Entry(folder: $0, podcasts: filed[$0.id] ?? []) }
        // A podcast whose folder is gone is never hidden.
        unfiled = podcasts.filter { !($0.folderID.map(known.contains) ?? false) }
    }
}

extension Shelf {
    public enum Row: Identifiable {
        case folder(Entry)
        case podcast(Podcast)

        var isFolder: Bool {
            if case .folder = self { true } else { false }
        }

        public var id: String {
            switch self {
            case .folder(let entry): "folder-\(entry.id)"
            case .podcast(let podcast): "podcast-\(podcast.id)"
            }
        }
    }

    /// The library screen's one list.
    public var rows: [Row] { folders.map(Row.folder) + unfiled.map(Row.podcast) }

    /// A drag in `rows`, as each kind's new order. Kinds keep their own
    /// order, so a row dropped among the other kind lands at its nearest end.
    public func moving(_ offsets: IndexSet, to destination: Int) -> (folders: [Int64], unfiled: [Int64]) {
        let moved = rows.moving(offsets, to: destination)
        return (moved.compactMap { if case .folder(let e) = $0 { e.id } else { nil } },
                moved.compactMap { if case .podcast(let p) = $0 { p.id } else { nil } })
    }
}

extension Shelf {
    /// The grid's drag: the row `id` takes `target`'s place. Nil when either
    /// row is gone or they differ in kind, since folders always come first.
    public func moving(_ id: String, onto target: String) -> (folders: [Int64], unfiled: [Int64])? {
        guard let from = rows.firstIndex(where: { $0.id == id }),
              let to = rows.firstIndex(where: { $0.id == target }),
              rows[from].isFolder == rows[to].isFolder else { return nil }
        return moving([from], to: to > from ? to + 1 : to)
    }
}

extension Shelf {
    /// The grid's drop: podcast row `id` let go on folder row `target` files it there.
    public func filing(_ id: String, into target: String) -> (podcast: Podcast, folderID: Int64)? {
        guard case .podcast(let podcast)? = rows.first(where: { $0.id == id }),
              case .folder(let entry)? = rows.first(where: { $0.id == target }) else { return nil }
        return (podcast, entry.id)
    }
}

extension Array {
    /// SwiftUI's `onMove` arithmetic, as a value.
    public func moving(_ offsets: IndexSet, to destination: Int) -> Self {
        let picked = offsets.map { self[$0] }
        var rest = enumerated().filter { !offsets.contains($0.offset) }.map(\.element)
        rest.insert(contentsOf: picked, at: destination - offsets.count(in: 0..<destination))
        return rest
    }
}

extension [Shelf.Row] {
    /// The rows VoiceOver can move `id` past: its neighbours of the same kind.
    public func neighbours(of id: String) -> (earlier: String?, later: String?) {
        guard let index = firstIndex(where: { $0.id == id }) else { return (nil, nil) }
        let kin = { (other: Int) -> String? in
            guard indices.contains(other), self[other].isFolder == self[index].isFolder else { return nil }
            return self[other].id
        }
        return (kin(index - 1), kin(index + 1))
    }
}
