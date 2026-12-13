import Foundation

/// Reads a body up to a byte limit, for downloads whose size a feed decides.
public enum CappedBytes {
    /// The bytes, or nil as soon as there are more than `limit`.
    public static func collect<S: AsyncSequence>(_ bytes: S, limit: Int) async throws -> Data? where S.Element == UInt8 {
        var data = Data()
        for try await byte in bytes {
            guard data.count < limit else { return nil }
            data.append(byte)
        }
        return data
    }
}
