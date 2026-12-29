import InstallerCore
import SwiftUI

struct LibraryView: View {
    let library: Library
    @State private var removing: Plugin?
    @State private var isRemoving = false

    var body: some View {
        List(library.plugins, id: \.name) { plugin in
            PluginRow(plugin: plugin, library: library) {
                removing = plugin
                isRemoving = true
            }
        }
        .overlay { if library.plugins.isEmpty { empty } }
        .safeAreaInset(edge: .bottom) {
            if library.needsRestart {
                Label(restart, systemImage: "arrow.clockwise.circle")
                    .frame(maxWidth: .infinity)
                    .padding()
                    .background(.bar)
            }
        }
        .toolbar { toolbar }
        .onChange(of: library.completed) {
            AccessibilityNotification.Announcement("Done. \(restart)").post()
        }
        // Not on the row's button. That goes once the plug-in is removed, and
        // the dialog would never be told it had closed.
        .confirmationDialog(
            "Remove \(removing?.name ?? "")?", isPresented: $isRemoving, presenting: removing
        ) { plugin in
            Button("Remove", role: .destructive) { Task { await library.remove(plugin) } }
        } message: { _ in
            Text("Your presets stay.")
        }
        .alert("There was a problem", isPresented: hasProblem) {
        } message: {
            Text(library.problem ?? "")
        }
    }

    private let restart = "Restart your DAW to load the changes."

    @ViewBuilder private var empty: some View {
        if library.isBusy {
            ProgressView()
        } else {
            ContentUnavailableView {
                Label("Couldn’t Load the Plug-ins", systemImage: "exclamationmark.triangle")
            } description: {
                Text("Check your internet connection, then try again.")
            } actions: {
                Button("Try Again") { Task { await library.refresh() } }
            }
        }
    }

    @ToolbarContentBuilder private var toolbar: some ToolbarContent {
        ToolbarItem {
            Picker("Channel", selection: Binding(get: { library.channel }, set: { library.choose($0) })) {
                Text("Stable").tag(Channel.stable)
                Text("Beta").tag(Channel.beta)
            }
            .pickerStyle(.segmented)
            .disabled(library.isBusy)
            .help("Betas come out first, and are less tested.")
        }
        ToolbarItem {
            Button("Check for Updates", systemImage: "arrow.clockwise") { Task { await library.refresh() } }
                .keyboardShortcut("r")
                .disabled(library.isBusy)
        }
        ToolbarItem {
            Button("Update All") { Task { await library.updateAll() } }
                .disabled(library.isBusy || library.updates.isEmpty)
        }
    }

    private var hasProblem: Binding<Bool> {
        Binding(get: { library.problem != nil }, set: { if !$0 { library.problem = nil } })
    }
}

private struct PluginRow: View {
    let plugin: Plugin
    let library: Library
    let remove: () -> Void
    @State private var isShowingNews = false

    var body: some View {
        VStack(alignment: .leading) {
            HStack {
                VStack(alignment: .leading) {
                    Text(plugin.name).font(.headline)
                    Text(plugin.status).foregroundStyle(.secondary)
                }
                Spacer()
                if library.working == plugin.name {
                    ProgressView().controlSize(.small).accessibilityLabel("Changing \(plugin.name)")
                } else {
                    buttons.disabled(library.isBusy)
                }
            }
            if let offered = plugin.offered, !plugin.news.isEmpty {
                // A DisclosureGroup has no arrow in a list's row.
                Button {
                    isShowingNews.toggle()
                } label: {
                    Label(
                        "What’s new in \(offered.version.description)",
                        systemImage: isShowingNews ? "chevron.down" : "chevron.right")
                }
                // Not .link, which VoiceOver would call a link.
                .buttonStyle(.borderless)
                .foregroundStyle(.tint)
                .font(.callout)
                .accessibilityLabel("What’s new in \(plugin.name) \(offered.version.description)")
                .accessibilityValue(isShowingNews ? "Shown" : "Hidden")
                if isShowingNews {
                    ForEach(plugin.news, id: \.self) { change in
                        Text("• \(markdown(change))")
                            .font(.callout)
                            .frame(maxWidth: .infinity, alignment: .leading)
                    }
                }
            }
        }
        .padding(.vertical, 6)
    }

    @ViewBuilder private var buttons: some View {
        if plugin.installed != nil {
            Button("Remove", action: remove)
                .accessibilityLabel("Remove \(plugin.name)")
        }
        if let action = plugin.action {
            Button(action.rawValue) { Task { await library.install([plugin]) } }
                .accessibilityLabel("\(action.rawValue) \(plugin.name)")
        }
    }

    private func markdown(_ text: String) -> AttributedString {
        (try? AttributedString(markdown: text)) ?? AttributedString(text)
    }
}
