import SwiftUI

extension View {
    /// Every tab's menu: Settings and About first, then what the tab adds.
    func appMenu(id: String = "tab-menu", label: String = "Menu",
                 @ViewBuilder _ items: () -> some View = { EmptyView() }) -> some View {
        modifier(AppMenu(id: id, label: label, items: items()))
    }
}

private struct AppMenu<Items: View>: ViewModifier {
    @Environment(AppModel.self) private var model
    @State private var showingAbout = false
    let id: String
    let label: String
    let items: Items

    func body(content: Content) -> some View {
        content
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Menu {
                        Button("Settings", systemImage: "gearshape") { model.showingSettings = true }
                        Button("About", systemImage: "info.circle") { showingAbout = true }
                        Divider()
                        items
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
