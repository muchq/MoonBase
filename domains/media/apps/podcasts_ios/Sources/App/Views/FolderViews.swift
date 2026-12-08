import PodcastKit
import SwiftUI

struct FolderRoute: Hashable {
    let id: Int64
}

struct FolderRow: View {
    let entry: Shelf.Entry

    var body: some View {
        HStack(spacing: 12) {
            Image(systemName: "folder.fill")
                .font(.title2).foregroundStyle(.tint)
                .frame(width: 56, height: 56)
                .background(.quaternary, in: RoundedRectangle(cornerRadius: 7))
            VStack(alignment: .leading, spacing: 2) {
                Text(entry.folder.name).font(.headline).lineLimit(2)
                Text(entry.podcasts.count == 1 ? "1 podcast" : "\(entry.podcasts.count) podcasts")
                    .font(.subheadline).foregroundStyle(.secondary)
            }
        }
    }
}

struct FolderView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    let folderID: Int64
    @State private var renaming = false

    var body: some View {
        let entry = model.shelf.folders.first { $0.id == folderID }
        List {
            ForEach(entry?.podcasts ?? []) { podcast in
                NavigationLink(value: podcast.id) { PodcastRow(podcast: podcast) }
                    .contextMenu { MoveToFolderMenu(podcast: podcast) }
                    .swipeActions {
                        Button("Unsubscribe", role: .destructive) { model.unsubscribe(podcast) }
                    }
            }
        }
        .listStyle(.plain)
        .overlay {
            if entry?.podcasts.isEmpty ?? false {
                ContentUnavailableView("Empty Folder", systemImage: "folder",
                                       description: Text("Touch and hold a podcast in your library to move it here."))
            }
        }
        .navigationTitle(entry?.folder.name ?? "")
        .toolbar {
            if let folder = entry?.folder {
                Menu {
                    Button("Rename", systemImage: "pencil") { renaming = true }
                    Button("Delete Folder", systemImage: "trash", role: .destructive) {
                        model.deleteFolder(folder)
                        dismiss()
                    }
                } label: {
                    Image(systemName: "ellipsis.circle")
                }
            }
        }
        .folderNameAlert("Rename Folder", isPresented: $renaming, initial: entry?.folder.name ?? "") { name in
            if let folder = entry?.folder { model.renameFolder(folder, to: name) }
        }
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

/// Files a podcast in one folder, a new one, or none.
struct MoveToFolderMenu: View {
    @Environment(AppModel.self) private var model
    let podcast: Podcast

    var body: some View {
        Menu("Move to Folder", systemImage: "folder") {
            ForEach(model.folders) { folder in
                Button(folder.name, systemImage: podcast.folderID == folder.id ? "checkmark" : "folder") {
                    model.move(podcast, to: folder.id)
                }
                .disabled(podcast.folderID == folder.id)
            }
            Button("New Folder…", systemImage: "folder.badge.plus") { model.requestNewFolder(for: podcast) }
            if podcast.folderID != nil {
                Button("Remove from Folder", systemImage: "folder.badge.minus") { model.move(podcast, to: nil) }
            }
        }
    }
}

extension View {
    /// An alert with a name field, for creating or renaming a folder.
    func folderNameAlert(_ title: String, isPresented: Binding<Bool>, initial: String = "",
                         onSave: @escaping (String) -> Void) -> some View {
        modifier(FolderNameAlert(title: title, isPresented: isPresented, initial: initial, onSave: onSave))
    }
}

private struct FolderNameAlert: ViewModifier {
    let title: String
    @Binding var isPresented: Bool
    let initial: String
    let onSave: (String) -> Void
    @State private var name = ""

    func body(content: Content) -> some View {
        content
            .alert(title, isPresented: $isPresented) {
                TextField("Name", text: $name)
                Button("Save") { onSave(name) }
                Button("Cancel", role: .cancel) {}
            }
            .onChange(of: isPresented) { _, shown in
                if shown { name = initial }
            }
    }
}
