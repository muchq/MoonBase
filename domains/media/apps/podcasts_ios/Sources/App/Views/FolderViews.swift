import PodcastKit
import SwiftUI
import UIKit

struct FolderRoute: Hashable {
    let id: Int64
}

struct FolderRow: View {
    @Environment(AppModel.self) private var model
    let entry: Shelf.Entry

    var body: some View {
        HStack(spacing: 12) {
            Image(systemName: "folder.fill")
                .font(.title2).foregroundStyle(.tint)
                .frame(width: 56, height: 56)
                .background(.quaternary.opacity(model.folderOpacity), in: RoundedRectangle(cornerRadius: 7))
                .overlay(RoundedRectangle(cornerRadius: 7).strokeBorder(.secondary, lineWidth: 1))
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
    @State private var adding = false
    @State private var folderToDelete: Folder?

    var body: some View {
        let entry = model.shelf.folders.first { $0.id == folderID }
        Group {
            if model.libraryLayout == .grid {
                ScrollView {
                    ShelfGrid(rows: (entry?.podcasts ?? []).map(Shelf.Row.podcast), move: { id, target in
                        // Read now: a move held for a closing menu runs after redraws.
                        let podcasts = model.shelf.folders.first { $0.id == folderID }?.podcasts ?? []
                        if let order = Shelf(folders: [], podcasts: podcasts).moving(id, onto: target) {
                            model.reorderPodcasts(order.unfiled)
                        }
                    })
                }
            } else {
                List {
                    ForEach(entry?.podcasts ?? []) { podcast in
                        NavigationLink(value: podcast.id) { PodcastRow(podcast: podcast) }
                            .contextMenu { PodcastActions(podcast: podcast) }
                            .swipeActions {
                                Button("Unsubscribe") { model.unsubscribing = podcast }.tint(.red)
                            }
                            .swipeActions(edge: .leading) {
                                Button("Remove from Folder", systemImage: "folder.badge.minus") { model.move(podcast, to: nil) }
                            }
                    }
                    .onMove { model.reorderPodcasts((entry?.podcasts ?? []).map(\.id).moving($0, to: $1)) }
                    .rowsOverBackground()
                }
                .listStyle(.plain)
            }
        }
        .tabBackground()
        .overlay {
            if entry?.podcasts.isEmpty ?? false {
                ContentUnavailableView {
                    Label("Empty Folder", systemImage: "folder")
                } actions: {
                    Button("Add Podcasts") { adding = true }
                }
            }
        }
        .navigationTitle(entry?.folder.name ?? "")
        .appMenu(id: "folder-menu", label: "Folder Options", showing: entry?.folder) {
            if let folder = entry?.folder {
                Button("Add Podcasts…", systemImage: "plus") { adding = true }
                Button("Sort A–Z", systemImage: "arrow.up.arrow.down") { model.sortPodcastsAlphabetically(in: folder.id) }
                Button("Rename", systemImage: "pencil") { renaming = true }
                Button("Delete Folder", systemImage: "trash", role: .destructive) { folderToDelete = folder }
            }
        }
        .folderNameAlert("Rename Folder", isPresented: $renaming, initial: entry?.folder.name ?? "", renaming: folderID) { name in
            if let folder = entry?.folder { model.renameFolder(folder, to: name) }
        }
        .deleteFolderConfirmation($folderToDelete) { dismiss() }
        .sheet(isPresented: $adding) { AddPodcastsSheet(folderID: folderID) }
        .safeAreaInset(edge: .bottom) { MiniPlayer() }
    }
}

/// Files many podcasts at once: an OPML import without folders arrives unfiled.
struct AddPodcastsSheet: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    let folderID: Int64
    @Environment(\.accessibilityShowButtonShapes) private var shapes
    @State private var selection = Set<Int64>()
    @State private var query = ""

    var body: some View {
        let names = Dictionary(uniqueKeysWithValues: model.folders.map { ($0.id, $0.name) })
        NavigationStack {
            // A picker, not an arrangement: A–Z, searchable.
            let candidates = Podcast.matching(query, in: model.podcasts.filter { $0.folderID != folderID })
                .sorted { Library.alphabetical($0.title, $1.title) }
            List(candidates, selection: $selection) { podcast in
                VStack(alignment: .leading, spacing: 2) {
                    Text(podcast.title).lineLimit(2)
                    if let name = podcast.folderID.flatMap({ names[$0] }) {
                        Label(name, systemImage: "folder").font(.caption).foregroundStyle(.secondary)
                    }
                }
            }
            .environment(\.editMode, .constant(.active))
            .searchable(text: $query, prompt: "Find a podcast")
            // Searching hides the bar by default, and Add with it.
            .searchPresentationToolbarBehavior(.avoidHidingContent)
            .navigationTitle("shapes \(shapes ? "on" : "off")")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { ProbeButton(title: "Cancel") { dismiss() } }
                ToolbarItem(placement: .confirmationAction) {
                    ProbeButton(title: selection.isEmpty ? "Add" : "Add \(selection.count)") {
                        model.move(Array(selection), to: folderID)
                        dismiss()
                    }
                    .disabled(selection.isEmpty)
                }
            }
        }
    }
}

/// A podcast row's long-press menu.
struct PodcastActions: View {
    @Environment(AppModel.self) private var model
    let podcast: Podcast

    var body: some View {
        // The folders sit in the menu itself: a submenu's first tap can be dropped
        // while a long-press menu is still appearing.
        Section("Move to Folder") { FolderChoices(podcast: podcast) }
        Button("Unsubscribe", systemImage: "trash", role: .destructive) { model.unsubscribing = podcast }
    }

    /// The same actions, for a menu UIKit owns.
    static func menu(for podcast: Podcast, model: AppModel, later: @escaping ShelfMenus.Later) -> UIMenu {
        var filing: [UIMenuElement] = model.folders.map { folder in
            let here = podcast.folderID == folder.id
            return UIAction(title: folder.name, image: UIImage(systemName: here ? "checkmark" : "folder"),
                            attributes: here ? .disabled : []) { _ in
                later { model.move(podcast, to: folder.id) }
            }
        }
        filing.append(UIAction(title: "New Folder…", image: UIImage(systemName: "folder.badge.plus")) { _ in
            later { model.requestNewFolder(for: podcast) }
        })
        if podcast.folderID != nil {
            filing.append(UIAction(title: "Remove from Folder", image: UIImage(systemName: "folder.badge.minus")) { _ in
                later { model.move(podcast, to: nil) }
            })
        }
        return UIMenu(children: [
            UIMenu(title: "Move to Folder", options: .displayInline, children: filing),
            UIAction(title: "Unsubscribe", image: UIImage(systemName: "trash"), attributes: .destructive) { _ in
                later { model.unsubscribing = podcast }
            },
        ])
    }
}

/// Files a podcast in one folder, a new one, or none, as a submenu.
struct MoveToFolderMenu: View {
    let podcast: Podcast

    var body: some View {
        Menu("Move to Folder", systemImage: "folder") { FolderChoices(podcast: podcast) }
    }
}

/// One button per folder, then New Folder and, for a filed podcast, Remove.
private struct FolderChoices: View {
    @Environment(AppModel.self) private var model
    let podcast: Podcast

    var body: some View {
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

extension View {
    /// Asks before deleting: a folder holds filing work that can't be undone.
    func deleteFolderConfirmation(_ folder: Binding<Folder?>, onDelete: @escaping () -> Void = {}) -> some View {
        modifier(DeleteFolderConfirmation(folder: folder, onDelete: onDelete))
    }

    /// An alert with a name field, for creating or renaming a folder.
    /// Save is disabled while the name is empty or taken, so a clash never
    /// surfaces as an error alert racing this one's dismissal.
    func folderNameAlert(_ title: String, isPresented: Binding<Bool>, initial: String = "", renaming: Int64? = nil,
                         onSave: @escaping (String) -> Void) -> some View {
        modifier(FolderNameAlert(title: title, isPresented: isPresented, initial: initial, renaming: renaming,
                                 onSave: onSave))
    }
}

private struct DeleteFolderConfirmation: ViewModifier {
    @Environment(AppModel.self) private var model
    @Binding var folder: Folder?
    let onDelete: () -> Void

    func body(content: Content) -> some View {
        content.confirmationDialog(
            "Delete \u{201C}\(folder?.name ?? "")\u{201D}?",
            isPresented: Binding(get: { folder != nil }, set: { if !$0 { folder = nil } }),
            titleVisibility: .visible,
            presenting: folder
        ) { folder in
            Button("Delete Folder", role: .destructive) {
                model.deleteFolder(folder)
                onDelete()
            }
        } message: { _ in
            Text("Its podcasts stay in your library, unfiled.")
        }
    }
}

private struct FolderNameAlert: ViewModifier {
    @Environment(AppModel.self) private var model
    let title: String
    @Binding var isPresented: Bool
    let initial: String
    let renaming: Int64?
    let onSave: (String) -> Void
    @State private var name = ""

    func body(content: Content) -> some View {
        content
            .alert(title, isPresented: $isPresented) {
                TextField("Name", text: $name)
                Button("Save") { onSave(name) }
                    .disabled(name.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty || taken)
                Button("Cancel", role: .cancel) {}
            } message: {
                Text(taken ? "There's already a folder with that name." : "")
            }
            .onChange(of: isPresented) { _, shown in
                if shown { name = initial }
            }
    }

    private var taken: Bool { model.isFolderNameTaken(name, except: renaming) }
}

struct ProbeButton: View {
    let title: String
    let action: () -> Void
    private var variant: Int { UserDefaults.standard.integer(forKey: "barVariant") }

    var body: some View {
        switch variant {
        case 1: Button(action: action) { Text(title).padding(.horizontal, 8) }
        case 2: Button(title, action: action).padding(.horizontal, 8)
        case 3: Button(title, action: action).buttonStyle(.plain).padding(.horizontal, 8)
        default: Button(title, action: action)
        }
    }
}
