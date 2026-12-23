@testable import PodcastKit
import XCTest

/// The one line each of Settings' screens shows beside its link.
final class SettingsSummaryTests: XCTestCase {
    func testAppearanceNamesTheBackground() {
        XCTAssertEqual(SettingsSummary.appearance(mode: .dark, background: .space, pastels: false), "Dark, Deep Space")
        XCTAssertEqual(SettingsSummary.appearance(mode: .system, background: .none, pastels: false), "System")
    }

    func testAppearanceAddsPastels() {
        XCTAssertEqual(SettingsSummary.appearance(mode: .light, background: .photo, pastels: true), "Light, Photo, Pastels")
    }

    func testDownloadsSaysManualOrAuto() {
        XCTAssertEqual(SettingsSummary.downloads(auto: false, transcribes: false), "Manual")
        XCTAssertEqual(SettingsSummary.downloads(auto: true, transcribes: false), "Auto")
    }

    func testDownloadsAddsTranscribing() {
        XCTAssertEqual(SettingsSummary.downloads(auto: true, transcribes: true), "Auto, Transcribed")
        XCTAssertEqual(SettingsSummary.downloads(auto: false, transcribes: true), "Manual, Transcribed")
    }

    func testStepsNamesTheInstrumentOnlyWhenPlaying() {
        let tuning = PianoTuning(key: 2, scale: .minor)
        XCTAssertEqual(SettingsSummary.steps(playing: true, timbre: .kalimba, tuning: tuning), "Kalimba in D Minor")
        XCTAssertEqual(SettingsSummary.steps(playing: false, timbre: .kalimba, tuning: tuning), "Off")
    }
}
