import Foundation

/// The library screen's layout: every folder, each with its podcasts, then
/// the unfiled podcasts. Podcasts keep the order they are given in.
public struct Shelf {
    public struct Entry: Identifiable {
        public var folder: Folder
        public var podcasts: [Podcast]
        public var id: Int64 { folder.id }
    }

    public var folders: [Entry]
    public var unfiled: [Podcast]

    public init(folders: [Folder], podcasts: [Podcast]) {
        let known = Set(folders.map(\.id))
        let filed = Dictionary(grouping: podcasts.filter { $0.folderID.map(known.contains) ?? false }) { $0.folderID! }
        self.folders = folders.map { Entry(folder: $0, podcasts: filed[$0.id] ?? []) }
        // A podcast whose folder is gone is never hidden.
        unfiled = podcasts.filter { !($0.folderID.map(known.contains) ?? false) }
    }
}
