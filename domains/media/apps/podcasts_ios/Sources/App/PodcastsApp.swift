import Combine
import MediaPlayer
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
                .environment(model)
                .onReceive(NotificationCenter.default.publisher(for: .MPMediaLibraryDidChange)
                    .receive(on: DispatchQueue.main)) { _ in
                    model.music.refresh(ifOpened: true, force: true)
                }
        }
        .onChange(of: scenePhase) { _, phase in
            switch phase {
            case .active:
                model.music.refresh(ifOpened: true)
                Task { await model.refreshAll() }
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
