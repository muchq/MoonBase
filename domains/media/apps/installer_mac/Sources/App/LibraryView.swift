import InstallerCore
import SwiftUI

/// The plug-ins, beside the poster of the one selected.
struct LibraryView: View {
    let library: Library
    /// The last one looked at, even after quitting.
    @AppStorage("plugin") private var selected = ""
    @State private var removing: Plugin?
    @State private var isRemoving = false
    @State private var isRemovingAll = false
    /// The height of the title bar, which the window adds to the height we ask for.
    @State private var titleBar: CGFloat = 0

    private var shown: Plugin? {
        library.plugins.first { $0.name == selected } ?? library.plugins.first
    }

    var body: some View {
        HStack(spacing: 0) {
            Sidebar(
                library: library, selection: Binding(get: { shown?.name }, set: { selected = $0 ?? selected }),
                removeAll: { isRemovingAll = true }
            )
                .frame(width: 220)
            Group {
                if let shown {
                    PluginPage(plugin: shown, library: library) {
                        removing = shown
                        isRemoving = true
                    }
                } else {
                    empty
                }
            }
            .frame(width: PosterView.size.width, height: PosterView.size.height)
        }
        .frame(height: PosterView.size.height)
        .ignoresSafeArea()
        .frame(height: PosterView.size.height - titleBar)
        .onGeometryChange(for: CGFloat.self) { $0.safeAreaInsets.top } action: { titleBar = $0 }
        .onChange(of: library.completed) {
            let words = ["Done.", library.notice].compactMap(\.self).joined(separator: " ")
            AccessibilityNotification.Announcement(words).post()
        }
        // Not on the page's button. That goes once the plug-in is removed, and
        // the dialog would never be told it had closed.
        .confirmationDialog(
            "Remove \(removing?.name ?? "")?", isPresented: $isRemoving, presenting: removing
        ) { plugin in
            Button("Remove", role: .destructive) { Task { await library.remove(plugin) } }
            // Those left over from an earlier choice.
            ForEach(plugin.extra, id: \.self) { format in
                Button("Remove Only the \(format.title)") { Task { await library.remove(plugin, format) } }
            }
        } message: { plugin in
            Text(plugin.keptByRemove)
        }
        .confirmationDialog("Remove everything that is installed?", isPresented: $isRemovingAll) {
            Button("Remove All", role: .destructive) { Task { await library.removeAll() } }
        } message: {
            Text("This removes \(library.installed.map(\.name).formatted()). \(library.keptByRemoveAll)")
        }
        .alert("There was a problem", isPresented: hasProblem) {
        } message: {
            Text(library.problem ?? "")
        }
    }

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

    private var hasProblem: Binding<Bool> {
        Binding(get: { library.problem != nil }, set: { if !$0 { library.problem = nil } })
    }
}

private struct Sidebar: View {
    let library: Library
    @Binding var selection: String?
    let removeAll: () -> Void
    @State private var isChoosing = false

    var body: some View {
        // Not bars over the list, whose rows would show through under the window's buttons.
        VStack(spacing: 0) {
            Color.clear.frame(height: 36)
            List(selection: $selection) {
                ForEach(library.sections, id: \.title) { title, plugins in
                    Section {
                        ForEach(plugins, id: \.name) { plugin in row(plugin) }
                    } header: {
                        Text(title).accessibilityAddTraits(.isHeader)
                    }
                    .collapsible(false)
                }
            }
            .listStyle(.sidebar)
            .scrollContentBackground(.hidden)
            VStack(spacing: 12) {
                if library.isUpdatingItself {
                    VStack(alignment: .leading, spacing: 6) {
                        Text("Updating MuchQ Installer").fontWeight(.medium)
                        Text(library.step?.title ?? "").monospacedDigit().font(.callout)
                        ProgressView(value: library.step?.fraction)
                            .progressViewStyle(.linear)
                            .accessibilityHidden(true)
                    }
                } else if let update = library.ownUpdate {
                    VStack(alignment: .leading, spacing: 6) {
                        VStack(alignment: .leading, spacing: 2) {
                            HStack(alignment: .firstTextBaseline) {
                                Text("MuchQ Installer").fontWeight(.semibold)
                                Spacer(minLength: 0)
                                Link("What’s New", destination: update.page)
                                    .font(.callout)
                                    .accessibilityLabel("What’s New in MuchQ Installer")
                            }
                            Text("Update to \(update.version.description)\(update.isBeta ? " beta" : "")").font(.callout)
                        }
                        Button {
                            Task { await library.updateItself(reopen: reopen) }
                        } label: {
                            Text("Update and Reopen").frame(maxWidth: .infinity)
                        }
                        .accessibilityLabel("Update and Reopen MuchQ Installer")
                        .controlSize(.large)
                        .disabled(library.isBusy)
                    }
                }
                if let title = library.progress ?? titleForAll {
                    VStack(spacing: 6) {
                        Button {
                            Task { await library.updates.isEmpty ? library.installAll() : library.updateAll() }
                        } label: {
                            // Says which it is on, whose row may be scrolled out of sight.
                            Text(title).monospacedDigit().frame(maxWidth: .infinity)
                        }
                        .buttonStyle(.borderedProminent)
                        .controlSize(.large)
                        .disabled(library.isBusy)
                        if titleForAll == installAll {
                            Text(library.installAllSize).font(.callout).foregroundStyle(.secondary)
                        }
                    }
                }
                Button {
                    isChoosing.toggle()
                } label: {
                    HStack {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("Install as").font(.callout).foregroundStyle(Color.secondary)
                            Text(library.formats.titles)
                                .lineLimit(1)
                                .minimumScaleFactor(0.8)
                                .foregroundStyle(Color.primary)
                        }
                        Spacer(minLength: 0)
                        Image(systemName: "chevron.up.chevron.down").imageScale(.small)
                    }
                    .contentShape(.rect)
                }
                .buttonStyle(.borderless)
                .accessibilityLabel("Install as")
                .accessibilityValue(library.formats.titles)
                .help("Choose what to install of each plug-in")
                .popover(isPresented: $isChoosing, arrowEdge: .trailing) { FormatChoice(library: library) }
                .disabled(library.isBusy)
                HStack {
                    Picker(
                        "Channel", selection: Binding(get: { library.channel }, set: { library.choose($0) })
                    ) {
                        Text("Stable").tag(Channel.stable)
                        Text("Beta").tag(Channel.beta)
                    }
                    .labelsHidden()
                    .pickerStyle(.segmented)
                    .help("Betas come out first, and are less tested.")
                    Spacer()
                    Menu("More", systemImage: "ellipsis.circle") {
                        Button(library.installs.isEmpty ? installAll : "\(installAll) (\(library.installAllSize))") {
                            Task { await library.installAll() }
                        }
                        .disabled(library.installs.isEmpty)
                        Divider()
                        Button("Remove All…", action: removeAll).disabled(library.installed.isEmpty)
                    }
                    .labelStyle(.iconOnly)
                    .menuStyle(.borderlessButton)
                    .menuIndicator(.hidden)
                    .fixedSize()
                    .help("Install every plug-in, or remove everything")
                    Button("Check for Updates", systemImage: "arrow.clockwise") {
                        Task { await library.refresh() }
                    }
                    .labelStyle(.iconOnly)
                    .buttonStyle(.borderless)
                    .keyboardShortcut("r")
                    .help("Check for updates")
                }
                .disabled(library.isBusy)
            }
            .padding(14)
        }
        .background(.background.secondary)
    }

    @ViewBuilder private func row(_ plugin: Plugin) -> some View {
        let isWorking = library.working == plugin.name
        HStack(spacing: 10) {
            PosterView.Thumbnail(plugin: plugin.name)
            VStack(alignment: .leading, spacing: 2) {
                Text(plugin.name).fontWeight(.semibold)
                Text(isWorking ? library.step?.title ?? plugin.summary : plugin.summary)
                    .monospacedDigit()
                    .font(.callout)
                    .lineLimit(1)
                    .minimumScaleFactor(0.8)
                    .foregroundStyle(plugin.installed != nil && plugin.action != nil ? .primary : .secondary)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            if isWorking {
                ProgressView(value: library.step?.fraction)
                    .progressViewStyle(.circular)
                    .controlSize(.small)
                    .accessibilityHidden(true)
            } else if plugin.installed != nil {
                Image(systemName: "checkmark.circle.fill").accessibilityLabel("\(plugin.name) installed")
            }
        }
        .padding(.vertical, 4)
    }

    private let installAll = "Install All"

    /// Nil when there is nothing out of date, and the player has chosen some and not others.
    private var titleForAll: String? {
        if !library.updates.isEmpty { return library.updateAllTitle }
        return !library.hasInstalledPlugIns && !library.installs.isEmpty ? installAll : nil
    }
}

/// This one is still running from the version that was replaced.
@MainActor private func reopen(_ app: URL) async throws {
    let configuration = NSWorkspace.OpenConfiguration()
    configuration.createsNewApplicationInstance = true
    _ = try await NSWorkspace.shared.openApplication(at: app, configuration: configuration)
    NSApplication.shared.terminate(nil)
}

private struct FormatChoice: View {
    let library: Library

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Install as").font(.headline).accessibilityAddTraits(.isHeader)
            ForEach(Format.allCases, id: \.self) { format in
                let isChosen = library.formats.contains(format)
                Toggle(isOn: Binding(get: { isChosen }, set: { library.choose(format, $0) })) {
                    Text(format.title)
                    Text(use(of: format))
                }
                .accessibilityLabel(format.title)
                .accessibilityHint(use(of: format))
                // Something has to be chosen.
                .disabled(library.isBusy || (isChosen && library.formats.count == 1))
            }
            Text("What you have installed stays as it is until you press Add, Update or Remove.")
                .font(.callout)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(16)
        .frame(width: 270, alignment: .leading)
    }

    private func use(of format: Format) -> String {
        switch format {
        case .vst3: "For MuchQ Studio and most DAWs"
        case .audioUnit: "For Logic and GarageBand"
        case .app: "Plays without a DAW. Synths only."
        }
    }
}

private struct PluginPage: View {
    let plugin: Plugin
    let library: Library
    let remove: () -> Void
    @Environment(\.colorSchemeContrast) private var contrast

    var body: some View {
        let poster = PosterView.poster(of: plugin.name)
        VStack(alignment: .leading, spacing: 0) {
            Text(plugin.name)
                .font(.system(size: 54, weight: .medium))
                .tracking(-1)
                .lineLimit(1)
                .minimumScaleFactor(0.5)
                .accessibilityAddTraits(.isHeader)
            if !poster.line.isEmpty { Text(poster.line).font(.title3.weight(.medium)).padding(.top, 2) }
            if !poster.about.isEmpty {
                Text(poster.about).fixedSize(horizontal: false, vertical: true).padding(.top, 8)
            }
            VStack(alignment: .leading, spacing: 2) {
                Text(plugin.status)
                if !plugin.size.isEmpty { Text(plugin.size) }
            }
            .foregroundStyle(Color(contrast == .increased ? poster.ink : poster.quiet))
            .fixedSize(horizontal: false, vertical: true)
            .padding(.top, 10)
            HStack(spacing: 8) {
                if library.working == plugin.name {
                    VStack(alignment: .leading, spacing: 6) {
                        Text(library.step?.title ?? "").fontWeight(.medium).monospacedDigit()
                        ProgressView(value: library.step?.fraction)
                            .progressViewStyle(.linear)
                            .tint(Color(poster.accent))
                            .frame(width: 200)
                            .accessibilityHidden(true)
                    }
                } else {
                    buttons(poster).disabled(library.isBusy)
                }
            }
            .frame(height: 36)
            .padding(.vertical, 20)
            if let offered = plugin.offered, !plugin.news.isEmpty {
                Text("What’s new in \(offered.version.description)")
                    .fontWeight(.semibold)
                    .accessibilityAddTraits(.isHeader)
                ScrollView {
                    VStack(alignment: .leading, spacing: 8) {
                        ForEach(plugin.news, id: \.self) { change in
                            HStack(alignment: .firstTextBaseline, spacing: 8) {
                                Text("•").foregroundStyle(Color(poster.accent)).accessibilityHidden(true)
                                Text(markdown(change))
                            }
                            .frame(maxWidth: .infinity, alignment: .leading)
                        }
                    }
                }
                .scrollBounceBehavior(.basedOnSize)
                .id(plugin.name)  // Each starts at the top.
                .padding(.top, 8)
            }
            Spacer(minLength: 0)
            if let notice = library.notice {
                Label(notice, systemImage: "arrow.clockwise").fontWeight(.medium).padding(.top, 12)
            }
        }
        .foregroundStyle(Color(poster.ink))
        .frame(width: PosterView.words.width, height: PosterView.words.height, alignment: .topLeading)
        .offset(x: PosterView.words.minX, y: PosterView.words.minY)
        .frame(width: PosterView.size.width, height: PosterView.size.height, alignment: .topLeading)
        .background { PosterView(plugin: plugin.name) }
        .environment(\.colorScheme, poster.isDark ? .dark : .light)
    }

    @ViewBuilder private func buttons(_ poster: Poster) -> some View {
        if let action = plugin.action {
            Button(action.rawValue) { Task { await library.install([plugin]) } }
                .accessibilityLabel("\(action.rawValue) \(plugin.name)")
                .buttonStyle(PosterButton(text: Color(poster.onAccent), fill: Color(poster.accent)))
        }
        if let app = plugin.app {
            Button("Open") { NSWorkspace.shared.open(app) }
                .accessibilityLabel("Open \(plugin.name)")
                .buttonStyle(PosterButton(text: Color(poster.ink), fill: Color(poster.ink).opacity(0.14)))
        }
        if plugin.installed != nil {
            Button("Remove", action: remove)
                .accessibilityLabel("Remove \(plugin.name)")
                .buttonStyle(PosterButton(text: Color(poster.ink), fill: Color(poster.ink).opacity(0.14)))
        }
    }

    private func markdown(_ text: String) -> AttributedString {
        (try? AttributedString(markdown: text)) ?? AttributedString(text)
    }
}

private struct PosterButton: ButtonStyle {
    let text: Color
    let fill: Color
    @Environment(\.isEnabled) private var isEnabled
    @Environment(\.colorSchemeContrast) private var contrast

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .fontWeight(.semibold)
            .foregroundStyle(text)
            .padding(.horizontal, 22)
            .frame(height: 36)
            .background(fill, in: .rect(cornerRadius: 10))
            .overlay { if contrast == .increased { RoundedRectangle(cornerRadius: 10).strokeBorder(text, lineWidth: 2) } }
            .contentShape(.rect(cornerRadius: 10))
            // Pressing doesn't fade it, which would make it harder to read.
            .scaleEffect(configuration.isPressed ? 0.96 : 1)
            .opacity(isEnabled ? 1 : 0.5)
    }
}
