import Foundation

/// The app's version against the oldest the hub races with (games_hub
/// client_tag.h, kMinIosVersion).
enum AppVersion {
    static let current = Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String

    /// Compared number by number. A version that can't be read is not
    /// older: a bad value on either side must not lock anyone out.
    static func isOlder(_ version: String?, than minimum: String?) -> Bool {
        guard let version = version.flatMap(parts), let minimum = minimum.flatMap(parts) else { return false }
        for i in 0..<max(version.count, minimum.count) {
            let (ours, theirs) = (i < version.count ? version[i] : 0, i < minimum.count ? minimum[i] : 0)
            if ours != theirs { return ours < theirs }
        }
        return false
    }

    private static func parts(_ version: String) -> [Int]? {
        let parts = version.split(separator: ".", omittingEmptySubsequences: false).map { part in
            part.allSatisfy { $0.isASCII && $0.isNumber } ? Int(part) : nil
        }
        return parts.contains(nil) ? nil : parts.compactMap { $0 }
    }
}
