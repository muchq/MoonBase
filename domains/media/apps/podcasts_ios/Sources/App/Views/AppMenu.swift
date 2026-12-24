import SwiftUI

extension View {
    /// Every screen's menu, behind the same three bars: Settings and About
    /// first, then what the screen adds.
    func appMenu(id: String, label: String,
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
                        Button("Settings", systemImage: "gearshape") { NSLog("PROBE settings tapped"); model.showingSettings = true }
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
