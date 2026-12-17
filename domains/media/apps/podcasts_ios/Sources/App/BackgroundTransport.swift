import Foundation
import PodcastKit

/// `DownloadTransport` over a background `URLSession`: transfers continue
/// while the app is suspended or terminated, and iOS relaunches it to hand
/// them over. A task carries its episode id as its description.
@MainActor
final class BackgroundTransport: NSObject, DownloadTransport {
    static let identifier = "com.muchq.podcasts.downloads"
    /// iOS's completion handler for a background relaunch, released once
    /// every event has been delivered.
    static let events = BackgroundEvents()

    private weak var downloads: Downloads?
    private var session: URLSession!
    /// So a cancel takes effect now, not after a later getAllTasks lands and
    /// catches the replacement download too.
    private var tasks: [Int64: URLSessionTask] = [:]

    /// The demo's own, so a reset's new model can open one while the old one
    /// is still being invalidated.
    private let identifier: String

    init(demo: Bool) {
        identifier = demo ? "\(Self.identifier).demo.\(UUID())" : Self.identifier
    }

    /// Opens the session, which starts delivering events, including those
    /// that finished while the app wasn't running.
    func attach(_ downloads: Downloads) {
        self.downloads = downloads
        let config = URLSessionConfiguration.background(withIdentifier: identifier)
        config.sessionSendsLaunchEvents = true
        config.isDiscretionary = false
        // Main, so the delegate callbacks can assume main-actor isolation.
        session = URLSession(configuration: config, delegate: self, delegateQueue: .main)
    }

    func start(_ episodeID: Int64, from url: URL) {
        let task = session.downloadTask(with: url)
        task.taskDescription = String(episodeID)
        tasks[episodeID]?.cancel()
        tasks[episodeID] = task
        cancelUnadopted(episodeID)
        task.resume()
    }

    /// Cancels every transfer and closes the session.
    func close() {
        session.invalidateAndCancel()
    }

    func cancel(_ episodeID: Int64) {
        tasks.removeValue(forKey: episodeID)?.cancel()
        cancelUnadopted(episodeID)
    }

    /// Tasks from before a relaunch aren't in `tasks` until `activeIDs` adopts
    /// them. Whatever the map holds when the list arrives is spared, so a
    /// download started meanwhile survives.
    private func cancelUnadopted(_ episodeID: Int64) {
        session.getAllTasks { all in
            let matching = all.filter { $0.taskDescription == String(episodeID) }
            guard !matching.isEmpty else { return }
            DispatchQueue.main.async {
                MainActor.assumeIsolated {
                    matching.filter { $0 !== self.tasks[episodeID] }.forEach { $0.cancel() }
                }
            }
        }
    }

    /// Every task the session holds, in any state: a completed one may not
    /// have been delivered yet. Adopts tasks from before a relaunch.
    func activeIDs() async -> Set<Int64> {
        for task in await session.allTasks {
            guard let id = task.taskDescription.flatMap(Int64.init), tasks[id] == nil else { continue }
            tasks[id] = task
        }
        return Set(tasks.keys)
    }

    private func forget(_ task: URLSessionTask, _ id: Int64) {
        if tasks[id] === task { tasks[id] = nil }
    }
}

extension BackgroundTransport: URLSessionDownloadDelegate {
    nonisolated func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask,
                                didFinishDownloadingTo location: URL) {
        guard let id = downloadTask.taskDescription.flatMap(Int64.init) else { return }
        let status = (downloadTask.response as? HTTPURLResponse)?.statusCode ?? 0
        // The temporary file is deleted when this returns.
        let staged = FileManager.default.temporaryDirectory.appending(path: "download-\(UUID().uuidString)")
        let ok = (200..<300).contains(status)
        let moved = ok && (try? FileManager.default.moveItem(at: location, to: staged)) != nil
        MainActor.assumeIsolated {
            forget(downloadTask, id)
            guard let downloads else {
                try? FileManager.default.removeItem(at: staged)
                return
            }
            guard moved else {
                // A client error won't fix itself; anything else may.
                let permanent = (400..<500).contains(status) && status != 408 && status != 429
                downloads.didFail(id, message: ok ? "Couldn't save the file" : "HTTP \(status)", retry: !permanent)
                return
            }
            do {
                try downloads.didFinish(id, file: staged)
            } catch {
                downloads.didFail(id, message: error.localizedDescription)
            }
        }
    }

    nonisolated func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask, didWriteData bytesWritten: Int64,
                                totalBytesWritten: Int64, totalBytesExpectedToWrite: Int64) {
        guard let id = downloadTask.taskDescription.flatMap(Int64.init), totalBytesExpectedToWrite > 0 else { return }
        let fraction = Double(totalBytesWritten) / Double(totalBytesExpectedToWrite)
        MainActor.assumeIsolated { downloads?.didProgress(id, fraction: fraction) }
    }

    /// Errors only: success arrives through didFinishDownloadingTo.
    nonisolated func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: (any Error)?) {
        guard let error, let id = task.taskDescription.flatMap(Int64.init) else { return }
        let cancelled = (error as? URLError)?.code == .cancelled
        let message = error.localizedDescription
        MainActor.assumeIsolated {
            forget(task, id)
            if !cancelled { downloads?.didFail(id, message: message) }
        }
    }

    nonisolated func urlSessionDidFinishEvents(forBackgroundURLSession session: URLSession) {
        MainActor.assumeIsolated { Self.events.eventsFinished() }
    }
}
