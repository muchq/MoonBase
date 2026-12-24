import PodcastKit
import SwiftUI

/// The tab bar along the bottom, within reach on a big phone. Settings picks
/// its tabs; with only Podcasts left, the bar goes away.
struct AppTabs: View {
    @Environment(AppModel.self) private var model

    private var tabColorScheme: ColorScheme? {
        switch model.appearance {
        case .system: nil
        case .light: .light
        case .dark: .dark
        }
    }

    var body: some View {
        @Bindable var model = model
        let tabs = model.tabs
        TabView(selection: $model.selectedTab) {
            ForEach(tabs) { tab in
                Tab(tab.title, systemImage: tab.systemImage, value: tab) {
                    // Read from the tab's content; on the TabView itself it does nothing.
                    screen(tab)
                        .environment(\.tabIsSelected, model.selectedTab == tab)
                        .toolbarVisibility(tabs.count > 1 ? .visible : .hidden, for: .tabBar)
                }
            }
        }
        // Rebuilt when the tabs change: reordered in place, a tab kept the
        // icon and screen of the one before it.
        .id(tabs)
        .preferredColorScheme(tabColorScheme)
        .alert("Something went wrong", isPresented: Binding(
            get: { model.errorMessage != nil },
            set: { if !$0 { model.errorMessage = nil } }
        )) {
            Button("OK", role: .cancel) {}
        } message: {
            Text(model.errorMessage ?? "")
        }
        .onChange(of: tabs) { _, shown in
            if !shown.contains(model.selectedTab) { model.selectedTab = .podcasts }
        }
        .sheet(isPresented: $model.showingSettings) {
            SettingsView().onAppear { NSLog("PROBE sheet appeared") }.onDisappear { NSLog("PROBE sheet gone") }.coversLibrary().preferredColorScheme(tabColorScheme)
        }
    }

    @ViewBuilder private func screen(_ tab: AppTab) -> some View {
        if tab == .podcasts {
            LibraryView()
        } else {
            NavigationStack { TabDestination(tab: tab, inTab: true) }
        }
    }
}

/// Optional screens use the same content when opened from the library menu.
struct TabDestination: View {
    let tab: AppTab
    /// As a tab, the screen carries the app menu, each under its own name, since
    /// other tabs stay in the hierarchy. Music and Up Next carry their own, with
    /// their items in it.
    var inTab = false

    var body: some View {
        if inTab && tab != .music && tab != .upNext {
            screen.appMenu(id: "\(tab.rawValue)-menu", label: "\(tab.title) Menu")
        } else {
            screen
        }
    }

    @ViewBuilder private var screen: some View {
        switch tab {
        case .podcasts: EmptyView()
        case .upNext: UpNextView(inTab: true).tabBackground()
        case .downloads: DownloadsView()
        case .transcripts: TranscriptSearchView()
        case .sound: SoundView()
        case .steps: StepsView()
        case .music: MusicView()
        case .playlists:
            PlaylistLibrary()
                .tabBackground()
                .safeAreaInset(edge: .bottom) { MiniPlayer() }
        }
    }
}
