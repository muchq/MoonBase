import SwiftUI
import UIKit

@main
struct PodcastsApp: App {
    @UIApplicationDelegateAdaptor private var delegate: AppDelegate
    @State private var model = AppModel()
    @Environment(\.scenePhase) private var scenePhase

    var body: some Scene {
        WindowGroup {
            LibraryView()
                .environment(model)
        }
        .onChange(of: scenePhase) { _, phase in
            switch phase {
            case .active: Task { await model.refreshAll() }
            case .background: model.saveProgress()
            default: break
            }
        }
    }
}

final class AppDelegate: NSObject, UIApplicationDelegate {
    /// iOS relaunched the app to deliver finished downloads; AppModel's
    /// transport reopens the session, and the handler says it's done.
    func application(_ application: UIApplication, handleEventsForBackgroundURLSession identifier: String,
                     completionHandler: @escaping () -> Void) {
        guard identifier == BackgroundTransport.identifier else { return completionHandler() }
        MainActor.assumeIsolated { BackgroundTransport.eventsHandled = completionHandler }
    }
}
