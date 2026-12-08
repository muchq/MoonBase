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
    /// iOS relaunched the app to deliver finished downloads. AppModel's
    /// transport has already reopened the session; the handler runs once its
    /// events are delivered, which may already have happened.
    func application(_ application: UIApplication, handleEventsForBackgroundURLSession identifier: String,
                     completionHandler: @escaping () -> Void) {
        guard identifier == BackgroundTransport.identifier else { return completionHandler() }
        MainActor.assumeIsolated { BackgroundTransport.events.handlerArrived(completionHandler) }
    }
}
