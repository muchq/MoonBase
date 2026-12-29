import InstallerCore
import SwiftUI

@main
struct InstallerApp: App {
    @State private var library = Library()

    var body: some Scene {
        // Closing the only window quits, so nothing is left running.
        Window("MuchQ Installer", id: "main") {
            LibraryView(library: library)
                .task { await library.refresh() }
        }
        .windowStyle(.hiddenTitleBar)
        .windowResizability(.contentSize)
    }
}
