import SwiftUI

extension View {
    /// Every screen's menu, behind the same three bars: Settings and About
    /// first, then what the screen adds. `showing` is every value those items
    /// are built from: they're rebuilt only when it changes.
    func appMenu(id: String, label: String, showing: some Equatable & Sendable,
                 @ViewBuilder _ items: () -> some View) -> some View {
        modifier(AppMenu(id: id, label: label, showing: showing, items: items()))
    }

    func appMenu(id: String, label: String) -> some View {
        appMenu(id: id, label: label, showing: 0) { EmptyView() }
    }
}

private struct AppMenu<Showing: Equatable & Sendable, Items: View>: ViewModifier {
    @Environment(AppModel.self) private var model
    @State private var showingAbout = false
    let id: String
    let label: String
    let showing: Showing
    let items: Items

    func body(content: Content) -> some View {
        let _ = RedrawLog.note(id)
        content
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Menu {
                        AppMenuItems(model: model, showingAbout: $showingAbout, showing: showing, items: items)
                            .equatable()
                    } label: {
                        Image(systemName: "line.3.horizontal")
                    }
                    .accessibilityLabel(label)
                    .accessibilityIdentifier(id)
                }
            }
            .sheet(isPresented: $showingAbout) { AboutView().coversLibrary() }
    }
}

/// Rebuilding an open menu drops the tap that's under way, and a screen
/// redraws with every refresh and each percent of a download.
private struct AppMenuItems<Showing: Equatable & Sendable, Items: View>: View, Equatable {
    let model: AppModel
    @Binding var showingAbout: Bool
    let showing: Showing
    let items: Items

    nonisolated static func == (old: Self, new: Self) -> Bool { old.showing == new.showing }

    var body: some View {
        let _ = RedrawLog.note("menu items")
        Button("Settings", systemImage: "gearshape") { model.showingSettings = true }
        Button("About", systemImage: "info.circle") { showingAbout = true }
        Divider()
        items
    }
}
