import Foundation
import PodcastKit

/// `DownloadTransport` over a background `URLSession`: transfers continue
/// while the app is suspended or terminated, and iOS relaunches it to hand
/// them over. A task carries its episode id as its description.
@MainActor
final class BackgroundTransport: NSObject, DownloadTransport {
    static let identifier = "com.muchq.podcasts.downloads"
    /// Set by the app delegate when iOS relaunches the app for this session;
    /// called once every event has been delivered.
    static var eventsHandled: (() -> Void)?

    private weak var downloads: Downloads?
    private var session: URLSession!

    /// Opens the session, which starts delivering events, including those
    /// that finished while the app wasn't running.
    func attach(_ downloads: Downloads) {
        self.downloads = downloads
        let config = URLSessionConfiguration.background(withIdentifier: Self.identifier)
        config.sessionSendsLaunchEvents = true
        config.isDiscretionary = false
        // Main, so delegate callbacks can reach `Downloads` synchronously:
        // the finished file must be moved before the callback returns.
        session = URLSession(configuration: config, delegate: self, delegateQueue: .main)
    }

    func start(_ episodeID: Int64, from url: URL) {
        let task = session.downloadTask(with: url)
        task.taskDescription = String(episodeID)
        task.resume()
    }

    func cancel(_ episodeID: Int64) {
        session.getAllTasks { tasks in
            tasks.filter { $0.taskDescription == String(episodeID) }.forEach { $0.cancel() }
        }
    }

    func activeIDs() async -> Set<Int64> {
        Set(await session.allTasks
            .filter { $0.state == .running || $0.state == .suspended }
            .compactMap { $0.taskDescription.flatMap(Int64.init) })
    }
}

extension BackgroundTransport: URLSessionDownloadDelegate {
    nonisolated func urlSession(_ session: URLSession, downloadTask: URLSessionDownloadTask,
                                didFinishDownloadingTo location: URL) {
        guard let id = downloadTask.taskDescription.flatMap(Int64.init) else { return }
        let status = (downloadTask.response as? HTTPURLResponse)?.statusCode ?? 0
        // The temporary file is deleted when this returns.
        let staged = FileManager.default.temporaryDirectory.appending(path: "download-\(UUID().uuidString)")
        let moved = (200..<300).contains(status) && (try? FileManager.default.moveItem(at: location, to: staged)) != nil
        MainActor.assumeIsolated {
            guard let downloads else { return }
            guard moved else {
                downloads.didFail(id, message: status == 0 ? "Couldn't save the file" : "HTTP \(status)")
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
        if (error as? URLError)?.code == .cancelled { return }
        let message = error.localizedDescription
        MainActor.assumeIsolated { downloads?.didFail(id, message: message) }
    }

    nonisolated func urlSessionDidFinishEvents(forBackgroundURLSession session: URLSession) {
        MainActor.assumeIsolated {
            Self.eventsHandled?()
            Self.eventsHandled = nil
        }
    }
}
