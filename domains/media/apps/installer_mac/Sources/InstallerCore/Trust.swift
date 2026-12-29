import Foundation

enum Trust {
    /// Our team, a Developer ID Application certificate, and a pass from Apple's notary.
    static let requirement = """
        anchor apple generic and certificate leaf[subject.OU] = "7GFCSF3JE2" \
        and certificate leaf[field.1.2.840.113635.100.6.1.13] exists and notarized
        """

    static func check(_ bundle: URL, meets requirement: String = Trust.requirement) throws {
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
