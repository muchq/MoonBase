import PodcastKit
import XCTest

/// The sound machine across a call, Siri or an alarm, as the episode player does it.
final class SoundPlaybackTests: XCTestCase {
    func testAnInterruptionStopsTheSoundAndItComesBack() {
        var sound = SoundPlayback()
        sound.play()
        sound.interruptionBegan()
        XCTAssertFalse(sound.isPlaying)
        sound.interruptionEnded(shouldResume: true)
        XCTAssertTrue(sound.isPlaying)
    }

    func testItStaysStoppedWhenIOSSaysNotToResume() {
        var sound = SoundPlayback()
        sound.play()
        sound.interruptionBegan()
        sound.interruptionEnded(shouldResume: false)
        XCTAssertFalse(sound.isPlaying)
    }

    func testSoundStoppedByHandStaysStopped() {
        var sound = SoundPlayback()
        sound.play()
        sound.stop()
        sound.interruptionBegan()
        sound.interruptionEnded(shouldResume: true)
        XCTAssertFalse(sound.isPlaying)
    }

    func testStoppingDuringAnInterruptionHolds() {
        var sound = SoundPlayback()
        sound.play()
        sound.interruptionBegan()
        sound.stop()
        sound.interruptionEnded(shouldResume: true)
        XCTAssertFalse(sound.isPlaying)
    }
}
