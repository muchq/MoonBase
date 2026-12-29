import InstallerCore
import SwiftUI

@main
struct InstallerApp: App {
    @State private var library = Library()

    var body: some Scene {
        // Closing the only window quits, so nothing is left running.
        Window("MuchQ Installer", id: "main") {
            LibraryView(library: library)
                .frame(minWidth: 520, minHeight: 360)
                .task { await library.refresh() }
        }
        .defaultSize(width: 600, height: 520)
    }
}
