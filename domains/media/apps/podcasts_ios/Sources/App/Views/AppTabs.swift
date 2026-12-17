import PodcastKit
import SwiftUI

/// The tab bar along the bottom, within reach on a big phone. Settings picks
/// its tabs; with only Podcasts left, the bar goes away.
struct AppTabs: View {
    @Environment(AppModel.self) private var model
    @State private var selection = AppTab.podcasts

    var body: some View {
        @Bindable var model = model
        let tabs = model.tabs
        TabView(selection: $selection) {
            ForEach(tabs) { tab in
                Tab(tab.title, systemImage: tab.systemImage, value: tab) {
                    // Read from the tab's content; on the TabView itself it does nothing.
                    screen(tab).toolbarVisibility(tabs.count > 1 ? .visible : .hidden, for: .tabBar)
                }
            }
        }
        // Rebuilt when the tabs change: reordered in place, a tab kept the
        // icon and screen of the one before it.
        .id(tabs)
        .onChange(of: tabs) { _, shown in
            if !shown.contains(selection) { selection = .podcasts }
        }
        .sheet(isPresented: $model.showingSettings) { SettingsView().coversLibrary() }
    }

    @ViewBuilder private func screen(_ tab: AppTab) -> some View {
        switch tab {
        case .podcasts: LibraryView()
        case .upNext: NavigationStack { UpNextView(inTab: true).tabBackground() }
        case .downloads: NavigationStack { DownloadsView() }
        case .transcripts: NavigationStack { TranscriptSearchView() }
        case .sound: NavigationStack { SoundView() }
        case .steps: NavigationStack { StepsView() }
        }
    }
}
