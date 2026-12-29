import Foundation

enum Trust {
    /// A Developer ID Application certificate, which only our Account Holder can make.
    static let ours = """
        anchor apple generic and certificate leaf[subject.OU] = "7GFCSF3JE2" \
        and certificate leaf[field.1.2.840.113635.100.6.1.13] exists
        """
    static let notarized = "notarized"

    static func check(_ bundle: URL) throws {
        try check(bundle, meets: "\(ours) and \(notarized)")
    }

    static func check(_ bundle: URL, meets requirement: String) throws {
        try execute("/usr/bin/codesign", "--verify", "--strict", "-R=\(requirement)", bundle.path)
    }
}

struct CommandFailed: LocalizedError {
    let command: String
    let output: String

    var errorDescription: String? { "\(command) failed: \(output)" }
}

func execute(_ command: String, _ arguments: String...) throws {
    let process = Process()
    let output = Pipe()
    process.executableURL = URL(filePath: command)
    process.arguments = arguments
    process.standardOutput = output
    process.standardError = output
    try process.run()
    let said = try output.fileHandleForReading.readToEnd() ?? Data()
    process.waitUntilExit()
    guard process.terminationStatus == 0 else {
        throw CommandFailed(command: command, output: String(decoding: said, as: UTF8.self))
    }
}
