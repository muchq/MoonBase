import Foundation

/// Notes when the library and its menu redraw, in a file a UI test names, so
/// a test that loses a menu tap shows whether a redraw took it (#1989).
/// Off outside `-demo`.
enum RedrawLog {
    private static let path: String? = {
        guard ProcessInfo.processInfo.arguments.contains("-demo") else { return nil }
        return ProcessInfo.processInfo.environment["REDRAW_LOG"]
    }()

    static func note(_ what: String) {
        guard let path, let file = FileHandle(forWritingAtPath: path) else { return }
        defer { try? file.close() }
        _ = try? file.seekToEnd()
        let time = Date.now.ISO8601Format(Date.ISO8601FormatStyle(includingFractionalSeconds: true))
        try? file.write(contentsOf: Data("\(time) \(what)\n".utf8))
    }
}
