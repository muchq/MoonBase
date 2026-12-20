import PodcastKit
import SwiftUI

struct PlaylistLibrary: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @State private var playlists: [MixedPlaylist] = []
    @State private var draft: MixedPlaylist?
    @State private var problem: String?
    let onPlay: () -> Void

    var body: some View {
        NavigationStack {
            List {
                Section {
                    Button("Save Up Next", systemImage: "plus") {
                        draft = MixedPlaylist(name: "", items: model.upcomingItems)
                    }
                    .disabled(model.upcomingItems.isEmpty)
                    .accessibilityIdentifier("save-up-next")
                } footer: {
                    Text("Save upcoming episodes, songs and timed mixes on this device. Playing a playlist replaces Up Next.")
                }
                Section {
                    ForEach(playlists) { list in
                        HStack {
                            Button { draft = list } label: {
                                VStack(alignment: .leading) {
                                    Text(list.name).font(.headline)
                                    if list.items.isEmpty {
                                        Text("Empty · Tap to append Up Next").font(.caption).foregroundStyle(.secondary)
                                    } else {
                                        Text(list.items.count == 1 ? "1 item" : "\(list.items.count) items")
                                            .font(.caption).foregroundStyle(.secondary)
                                    }
                                }
                                .frame(maxWidth: .infinity, alignment: .leading)
                                .contentShape(Rectangle())
                            }
                            .buttonStyle(.plain)
                            Button {
                                onPlay()
                                model.playPlaylist(list)
                            } label: {
                                Image(systemName: "play.circle.fill").font(.title).frame(width: 44, height: 44)
                            }
                            .buttonStyle(.borderless)
                            .disabled(list.items.isEmpty)
                            .accessibilityLabel("Play \(list.name)")
                        }
                        .swipeActions {
                            Button("Delete", systemImage: "trash", role: .destructive) {
                                do {
                                    try model.library.deletePlaylist(id: list.id)
                                    reload()
                                } catch { problem = error.localizedDescription }
                            }
                        }
                    }
                } footer: {
                    if let problem { Text(problem).foregroundStyle(.red) }
                }
            }
            .navigationTitle("Playlists")
            .toolbar {
                ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } }
            }
            .onAppear { reload() }
            .sheet(item: $draft, onDismiss: reload) { list in
                PlaylistEditor(draft: list, isNew: !playlists.contains { $0.id == list.id })
            }
        }
    }

    private func reload() {
        do {
            playlists = try model.library.mixedPlaylists()
            if playlists.contains(where: { $0.containsSongs }) { model.music.prepare() }
            problem = nil
        } catch { problem = error.localizedDescription }
    }
}

private struct PlaylistEditor: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @State var draft: MixedPlaylist
    let isNew: Bool
    @State private var problem: String?

    var body: some View {
        NavigationStack {
            List {
                Section {
                    TextField("Playlist name", text: $draft.name)
                        .accessibilityIdentifier("playlist-name")
                    if let problem { Text(problem).foregroundStyle(.red) }
                }
                Section {
                    ForEach(draft.items.indices, id: \.self) { index in
                        PlayableLabel(item: draft.items[index])
                    }
                    .onDelete { draft.items.remove(atOffsets: $0) }
                    .onMove { draft.items.move(fromOffsets: $0, toOffset: $1) }
                } header: {
                    HStack {
                        Text("Items")
                        Spacer()
                        EditButton()
                    }
                }
                if !isNew {
                    Button("Append Up Next", systemImage: "text.badge.plus") {
                        draft.append(model.upcomingItems)
                    }
                    .disabled(model.upcomingItems.isEmpty)
                }
            }
            .navigationTitle(isNew ? "New Playlist" : "Edit Playlist")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("Cancel") { dismiss() } }
                ToolbarItem(placement: .confirmationAction) {
                    Button("Save") {
                        do {
                            try model.library.savePlaylist(draft)
                            dismiss()
                        } catch { problem = error.localizedDescription }
                    }
                    .disabled(draft.name.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty || draft.items.isEmpty)
                    .accessibilityIdentifier("playlist-save")
                }
            }
        }
    }
}
