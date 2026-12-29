import InstallerCore
import SwiftUI

struct LibraryView: View {
    @Bindable var library: Library

    var body: some View {
        List(library.plugins, id: \.name) { PluginRow(plugin: $0, library: library) }
            .overlay { if library.plugins.isEmpty { empty } }
            .safeAreaInset(edge: .bottom) {
                if library.needsRestart {
                    Label("Restart your DAW to load the changes.", systemImage: "arrow.clockwise.circle")
                        .frame(maxWidth: .infinity)
                        .padding()
                        .background(.bar)
                }
            }
            .toolbar { toolbar }
            .alert("That didn’t work", isPresented: hasProblem) {
            } message: {
                Text(library.problem ?? "")
            }
    }

    @ViewBuilder private var empty: some View {
        if library.isBusy {
            ProgressView()
        } else {
            ContentUnavailableView {
                Label("No Plug-ins to Show", systemImage: "wifi.slash")
            } description: {
                Text("The list comes from GitHub.")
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
            .help("Betas come out first, and are less tested.")
        }
        ToolbarItem {
            Button("Check for Updates", systemImage: "arrow.clockwise") { Task { await library.refresh() } }
                .keyboardShortcut("r")
                .disabled(library.isBusy)
        }
        ToolbarItem {
            Button("Update All") { Task { await library.install(library.updates) } }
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
    @State private var isRemoving = false

    var body: some View {
        VStack(alignment: .leading) {
            HStack {
                VStack(alignment: .leading) {
                    Text(plugin.name).font(.headline)
                    Text(plugin.status).foregroundStyle(.secondary)
                }
                Spacer()
                if library.working == plugin.name {
                    ProgressView().controlSize(.small)
                } else {
                    buttons.disabled(library.isBusy)
                }
            }
            if let offered = plugin.offered, !offered.changes.isEmpty {
                DisclosureGroup("What’s new in \(offered.version.description)") {
                    ForEach(offered.changes, id: \.self) { change in
                        Text("• \(markdown(change))")
                            .frame(maxWidth: .infinity, alignment: .leading)
                    }
                }
                .font(.callout)
            }
        }
        .padding(.vertical, 6)
    }

    @ViewBuilder private var buttons: some View {
        if plugin.installed != nil {
            Button("Remove") { isRemoving = true }
                .confirmationDialog("Remove \(plugin.name)?", isPresented: $isRemoving) {
                    Button("Remove", role: .destructive) { Task { await library.remove(plugin) } }
                } message: {
                    Text("Your presets stay.")
                }
        }
        if let action = plugin.action {
            Button(action.rawValue) { Task { await library.install([plugin]) } }
        }
    }

    private func markdown(_ text: String) -> AttributedString {
        (try? AttributedString(markdown: text)) ?? AttributedString(text)
    }
}
