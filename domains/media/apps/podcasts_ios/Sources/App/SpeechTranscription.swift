import AVFoundation
import Foundation
import PodcastKit
import Speech

/// SpeechAnalyzer over a downloaded episode, in the phone's language where
/// there is a model for it, else US English. The model downloads on first use.
struct SpeechTranscription: Transcriber {
    /// Some older phones have no model at all.
    static var isAvailable: Bool { SpeechTranscriber.isAvailable }

    func cues(for file: URL, progress: @escaping @Sendable (TranscribeProgress) async -> Void) async throws -> [Cue] {
        let audio = try AVAudioFile(forReading: file)
        let duration = Double(audio.length) / audio.processingFormat.sampleRate
        let locale = await SpeechTranscriber.supportedLocale(equivalentTo: .current) ?? Locale(identifier: "en_US")
        let transcriber = SpeechTranscriber(locale: locale, transcriptionOptions: [], reportingOptions: [], attributeOptions: [])
        if let install = try await AssetInventory.assetInstallationRequest(supporting: [transcriber]) {
            // Polled: the download says how far it is, not when it moves.
            let download = install.progress
            let watch = Task {
                while !Task.isCancelled {
                    await progress(.preparing(download.fractionCompleted))
                    try? await Task.sleep(for: .milliseconds(250))
                }
            }
            defer { watch.cancel() }
            try await install.downloadAndInstall()
            // Finished before transcribing reports, so the stages arrive in order.
            watch.cancel()
            await watch.value
        }
        await progress(.heard(through: 0, of: duration))
        let analyzer = SpeechAnalyzer(modules: [transcriber])
        // Each final result is a phrase, with the stretch of audio it covers.
        async let heard = transcriber.results.reduce(into: [Cue]()) { cues, result in
            if let cue = Cue(heard: String(result.text.characters), start: result.range.start.seconds,
                             end: result.range.end.seconds, isFinal: result.isFinal) {
                cues.append(cue)
                await progress(.heard(through: cue.end, of: duration))
            }
        }
        do {
            if let end = try await analyzer.analyzeSequence(from: audio) {
                try await analyzer.finalizeAndFinish(through: end)
            } else {
                await analyzer.cancelAndFinishNow()
            }
        } catch {
            // Ends the results, so `heard` isn't left waiting on them.
            await analyzer.cancelAndFinishNow()
            throw error
        }
        return try await heard
    }
}
