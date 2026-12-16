import AVFoundation
import Foundation
import PodcastKit
import Speech

/// SpeechAnalyzer over a downloaded episode, in the phone's language where
/// there is a model for it, else US English. The model downloads on first use.
struct SpeechTranscription: Transcriber {
    /// Some older phones have no model at all.
    static var isAvailable: Bool { SpeechTranscriber.isAvailable }

    func cues(for file: URL) async throws -> [Cue] {
        let audio = try AVAudioFile(forReading: file)
        let locale = await SpeechTranscriber.supportedLocale(equivalentTo: .current) ?? Locale(identifier: "en_US")
        let transcriber = SpeechTranscriber(locale: locale, transcriptionOptions: [], reportingOptions: [], attributeOptions: [])
        if let install = try await AssetInventory.assetInstallationRequest(supporting: [transcriber]) {
            try await install.downloadAndInstall()
        }
        let analyzer = SpeechAnalyzer(modules: [transcriber])
        // Each final result is a phrase, with the stretch of audio it covers.
        async let heard = transcriber.results.reduce(into: [Cue]()) { cues, result in
            let text = String(result.text.characters).trimmingCharacters(in: .whitespacesAndNewlines)
            guard result.isFinal, !text.isEmpty else { return }
            cues.append(Cue(start: result.range.start.seconds, end: result.range.end.seconds, text: text))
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
