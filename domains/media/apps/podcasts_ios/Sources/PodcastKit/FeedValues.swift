import Foundation

/// Lenient readers for the scalar values feeds carry. Each returns nil rather
/// than guessing when the text is not the thing it claims to be.
enum FeedValues {
    /// `itunes:duration`: seconds, `MM:SS` or `HH:MM:SS`.
    static func duration(_ text: String) -> TimeInterval? {
        let parts = text.trimmingCharacters(in: .whitespaces).split(separator: ":", omittingEmptySubsequences: false)
        guard (1...3).contains(parts.count) else { return nil }
        var total: TimeInterval = 0
        for part in parts {
            guard let value = Double(part), value >= 0, value.isFinite else { return nil }
            total = total * 60 + value
        }
        return total
    }

    /// RFC 822 `pubDate` as feeds write it, or ISO 8601. A missing zone is UTC.
    static func date(_ text: String) -> Date? {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        if trimmed.range(of: #"^\d{4}-\d{2}-\d{2}T"#, options: .regularExpression) != nil {
            return iso8601(trimmed)
        }
        return rfc822(trimmed)
    }

    private static func iso8601(_ text: String) -> Date? {
        var text = text
        if text.range(of: #"(Z|[+-]\d{2}:?\d{2})$"#, options: .regularExpression) == nil { text += "Z" }
        let formatter = ISO8601DateFormatter()
        if let date = formatter.date(from: text) { return date }
        formatter.formatOptions.insert(.withFractionalSeconds)
        return formatter.date(from: text)
    }

    private static let months = ["jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"]
    private static let namedZones: [String: Int] = [
        "GMT": 0, "UT": 0, "UTC": 0, "Z": 0,
        "EST": -5, "EDT": -4, "CST": -6, "CDT": -5, "MST": -7, "MDT": -6, "PST": -8, "PDT": -7,
    ]

    private static func rfc822(_ text: String) -> Date? {
        var tokens = text.split(whereSeparator: { $0 == " " || $0 == "\t" }).map(String.init)
        if let first = tokens.first, first.hasSuffix(",") || first.allSatisfy(\.isLetter) {
            tokens.removeFirst()
        }
        guard (4...5).contains(tokens.count),
              let day = Int(tokens[0]),
              let month = months.firstIndex(of: String(tokens[1].lowercased().prefix(3))),
              var year = Int(tokens[2]) else { return nil }
        if tokens[2].count == 2 { year += 2000 }

        let clock = tokens[3].split(separator: ":").map { Int($0) }
        guard (2...3).contains(clock.count), !clock.contains(nil) else { return nil }
        let (hour, minute, second) = (clock[0]!, clock[1]!, clock.count == 3 ? clock[2]! : 0)
        guard (0..<24).contains(hour), (0..<60).contains(minute), (0..<61).contains(second) else { return nil }

        guard let offset = tokens.count == 5 ? zoneOffset(tokens[4]) : 0 else { return nil }

        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = TimeZone(secondsFromGMT: 0)!
        let components = DateComponents(year: year, month: month + 1, day: day,
                                        hour: hour, minute: minute, second: second)
        guard components.isValidDate(in: calendar), let local = calendar.date(from: components) else { return nil }
        return local.addingTimeInterval(TimeInterval(-offset))
    }

    /// Seconds east of UTC. An unrecognised zone name reads as UTC; a
    /// malformed numeric offset is an error.
    private static func zoneOffset(_ zone: String) -> Int? {
        if let sign = zone.first, sign == "+" || sign == "-" {
            var digits = zone.dropFirst()
            if digits.count == 5, digits.dropFirst(2).first == ":" { digits.remove(at: digits.index(digits.startIndex, offsetBy: 2)) }
            guard digits.count == 4, let hhmm = Int(digits) else { return nil }
            let seconds = (hhmm / 100) * 3600 + (hhmm % 100) * 60
            return sign == "-" ? -seconds : seconds
        }
        guard zone.allSatisfy(\.isLetter) else { return nil }
        return (namedZones[zone.uppercased()] ?? 0) * 3600
    }
}
