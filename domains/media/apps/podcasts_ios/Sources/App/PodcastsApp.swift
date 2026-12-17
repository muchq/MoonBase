import SwiftUI
import UIKit

@main
struct PodcastsApp: App {
    @UIApplicationDelegateAdaptor private var delegate: AppDelegate
    @State private var model = AppModel()
    @Environment(\.scenePhase) private var scenePhase

    var body: some Scene {
        WindowGroup {
            AppTabs()
                // A reset's new model rebuilds everything: tabs, sheets, navigation.
                .id(ObjectIdentifier(model))
                .environment(model)
                .onOpenURL { url in
                    // UI tests share one demo process; a launch costs ~10 s, a reset ~1 s.
                    guard model.isDemo, url == AppModel.demoReset else { return }
                    model.retire()
                    model = AppModel(demo: true)
                    // As at launch.
                    Task { [model] in await model.refreshAll() }
                }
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
    /// `-noAnimations`: UI tests act on settled screens instead of racing
    /// transitions on a slow simulator.
    func application(_ application: UIApplication,
                     didFinishLaunchingWithOptions options: [UIApplication.LaunchOptionsKey: Any]? = nil) -> Bool {
        if ProcessInfo.processInfo.arguments.contains("-noAnimations") { UIView.setAnimationsEnabled(false) }
        return true
    }

    /// iOS relaunched the app to deliver finished downloads. AppModel's
    /// transport has already reopened the session; the handler runs once its
    /// events are delivered, which may already have happened.
    func application(_ application: UIApplication, handleEventsForBackgroundURLSession identifier: String,
                     completionHandler: @escaping () -> Void) {
        guard identifier == BackgroundTransport.identifier else { return completionHandler() }
        MainActor.assumeIsolated { BackgroundTransport.events.handlerArrived(completionHandler) }
    }
}
