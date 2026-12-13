import PodcastKit
import SwiftUI
import UIKit

/// The app icon, small: About and the library's title.
struct AppIconImage: View {
    let size: CGFloat

    var body: some View {
        Image(uiImage: UIImage(named: "AppIconSmall") ?? UIImage())
            .resizable()
            .frame(width: size, height: size)
            .clipShape(RoundedRectangle(cornerRadius: size * 0.225, style: .continuous))
            .accessibilityHidden(true)
    }
}

struct AboutView: View {
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            VStack(spacing: 12) {
                AppIconImage(size: 96)
                Text("TippyCasts").font(.title.bold())
                Text(AppInfo.version(Bundle.main.infoDictionary ?? [:]))
                    .foregroundStyle(.secondary)
                    .accessibilityIdentifier("about-version")
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .navigationTitle("About")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } }
            }
        }
    }
}

struct SettingsView: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @State private var importing = false
    @State private var export: URL?

    var body: some View {
        @Bindable var model = model
        NavigationStack {
            Form {
                Section("Playback") {
                    Picker("Speed", selection: Binding(get: { model.player.speed }, set: { model.setSpeed($0) })) {
                        ForEach(PlaybackRules.speeds, id: \.self) { speed in
                            Text(speed.formatted(.number.precision(.fractionLength(0...1))) + "×").tag(speed)
                        }
                    }
                    .accessibilityIdentifier("settings-speed")
                }
                Section {
                    Toggle("Auto-download new podcasts", isOn: $model.autoDownloadsNewPodcasts)
                    Toggle("Delete downloads once played", isOn: $model.deletesPlayedDownloads)
                } header: {
                    Text("Downloads")
                } footer: {
                    Text("A podcast you add downloads its latest episode, then each new one; podcasts you have keep their own switch. Played downloads go once you move on, unless you downloaded them after playing.")
                }
                Section("Library") {
                    Button("Import OPML", systemImage: "square.and.arrow.down") { importing = true }
                    if let file = export {
                        ShareLink(item: file) { Label("Export OPML", systemImage: "square.and.arrow.up") }
                    }
                }
            }
            .task { export = model.exportOPML() }
            .navigationTitle("Settings")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() } }
            }
            .fileImporter(isPresented: $importing, allowedContentTypes: LibraryView.opmlTypes) { result in
                guard case .success(let url) = result else { return }
                Task { await model.importOPML(from: url) }
                dismiss()
            }
        }
    }
}
