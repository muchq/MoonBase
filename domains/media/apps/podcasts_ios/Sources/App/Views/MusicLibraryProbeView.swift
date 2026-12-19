#if MUSIC_LIBRARY_PROBE
import AVFoundation
import MediaPlayer
import PodcastKit
import StoreKit
import SwiftUI

/// Opt-in experiment for #1895. Never enqueue a song or change the audio session.
struct MusicLibraryProbeView: View {
    // App Store Connect can distribute the very same binary in production.
    // Only a verified sandbox install or the simulator fixture gets the link.
    static func isAvailable() async -> Bool {
        if demo { return true }
        do {
            guard case .verified(let transaction) = try await AppTransaction.shared else { return false }
            return transaction.environment == .sandbox
        } catch {
            return false
        }
    }

    #if targetEnvironment(simulator)
    private static let demo = ProcessInfo.processInfo.arguments.contains("-demo")
    #else
    private static let demo = false
    #endif

    @State private var scanning = false
    @State private var counts: MusicLibraryCounts?
    @State private var problem: String?

    var body: some View {
        List {
            Section {
                if scanning {
                    ProgressView("Checking songs…")
                    Button("Cancel", role: .cancel) { scanning = false }
                } else {
                    Button(counts == nil ? "Check Songs" : "Check Again") { scanning = true }
                        .accessibilityIdentifier("check-songs")
                }
            } footer: {
                Text(Self.demo ? "Demo counts only. No music library access."
                          : "Checks songs on this iPhone without playing them. Only totals are shown. Nothing is saved or shared.")
            }
            if let problem {
                Text(problem)
            }
            if let counts {
                Section("Songs") {
                    row("Total", counts.total)
                    row("With asset URL", counts.withURL)
                    row("Without asset URL", counts.missingURL)
                }
                if counts.total == 0 {
                    Text("No songs found in this library.")
                } else {
                    Section {
                        row("Playable", counts.playable)
                        row("Protected", counts.protectedAsset)
                        row("Unplayable", counts.unplayable)
                        row("Check failed", counts.unknown)
                    } header: {
                        Text("Songs with an asset URL")
                    } footer: {
                        Text("Playable means AVFoundation reports the asset can play. A missing URL alone doesn’t explain why a song is unavailable.")
                    }
                }
            }
        }
        .navigationTitle("Music Library")
        .navigationBarTitleDisplayMode(.inline)
        .task(id: scanning) {
            guard scanning else { return }
            counts = nil
            problem = nil
            defer { if !Task.isCancelled { scanning = false } }
            if Self.demo {
                var sample = MusicLibraryCounts()
                for result in [MusicLibraryCounts.Result.playable, .playable, .missingURL, .unknown] {
                    sample.record(result)
                }
                counts = sample
                return
            }
            let status = await MPMediaLibrary.requestAuthorization()
            guard !Task.isCancelled else { return }
            switch status {
            case .authorized:
                let result = await Self.scan()
                guard !Task.isCancelled else { return }
                counts = result
                if result == nil { problem = "Couldn’t read the music library. Try again." }
            case .denied:
                problem = "Allow Media & Apple Music access for TippyCasts in Settings, then try again."
            case .restricted:
                problem = "Music library access is restricted on this iPhone."
            case .notDetermined:
                problem = "Access hasn’t been granted. Try again."
            @unknown default:
                problem = "Music library access is unavailable."
            }
        }
    }

    private func row(_ label: String, _ count: Int) -> some View {
        LabeledContent(label, value: count.formatted())
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(label)
            .accessibilityValue(count.formatted())
    }

    // Keep the synchronous library query off the main actor. Check one asset
    // at a time so a large library doesn't open thousands of files at once.
    nonisolated private static func scan() async -> MusicLibraryCounts? {
        guard let songs = MPMediaQuery.songs().items else { return nil }
        var counts = MusicLibraryCounts()
        for song in songs {
            guard !Task.isCancelled else { return nil }
            guard let url = song.assetURL else {
                counts.record(.missingURL)
                continue
            }
            if song.hasProtectedAsset {
                counts.record(.protectedAsset)
                continue
            }
            do {
                let playable = try await AVURLAsset(url: url).load(.isPlayable)
                counts.record(playable ? .playable : .unplayable)
            } catch {
                counts.record(.unknown)
            }
        }
        return counts
    }
}
#endif
