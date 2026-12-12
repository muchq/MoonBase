import Foundation

/// A feed's episode description, which is usually HTML, as inline Markdown for
/// `AttributedString(markdown:)` with `.inlineOnlyPreservingWhitespace`.
/// Paragraphs and list items keep their breaks. Web links stay links, and so
/// do bare web addresses. Every other tag is dropped, and so are scripts and
/// styles with their contents.
public enum ShowNotes {
    public static func markdown(fromHTML html: String) -> String {
        var out = ""
        var link: (href: String?, text: String)?
        var rest = Substring(html.replacing(dropped, with: ""))

        func emit(_ markdown: String) {
            if link != nil { link!.text += markdown } else { out += markdown }
        }

        func closeLink() {
            defer { link = nil }
            guard let (href, text) = link else { return }
            guard let href else { return out += text }
            // Whitespace inside the anchor belongs outside the brackets.
            let lead = text.prefix { $0.isWhitespace }
            let trail = text.reversed().prefix { $0.isWhitespace }
            let words = text.trimmingCharacters(in: .whitespacesAndNewlines)
            out += words.isEmpty ? String(lead) : "\(lead)[\(words)](\(href))\(String(trail.reversed()))"
        }

        while let open = tagStart(in: rest) {
            emitText(rest[..<open], linked: link != nil, into: emit)
            guard let close = tagEnd(in: rest[open...]) else {
                rest = rest[open...]
                break
            }
            let tag = rest[rest.index(after: open)..<close]
            rest = rest[rest.index(after: close)...]
            let closing = tag.hasPrefix("/")
            let name = tag.drop { $0 == "/" }.prefix { $0.isLetter || $0.isNumber }.lowercased()
            switch name {
            case "br": emit("\n")
            case "li": if !closing { emit("\n• ") }
            case "p", "div", "ul", "ol", "blockquote", "h1", "h2", "h3", "h4", "h5", "h6": emit("\n\n")
            case "a":
                closeLink()
                if !closing { link = (webURL(fromAttributes: tag), "") }
            default: break
            }
        }
        emitText(rest, linked: link != nil, into: emit)
        if let (_, text) = link { out += text }
        return tidy(out)
    }

    // MARK: tags

    /// A `<` opens a tag only before `!`, or before a name (after an optional
    /// `/`) that ends at whitespace, `/` or `>`. So `x < y`, `<3` and
    /// `<host@show.com>` are text.
    private static func tagStart(in html: Substring) -> Substring.Index? {
        var from = html.startIndex
        while let open = html[from...].firstIndex(of: "<") {
            var rest = html[html.index(after: open)...]
            if rest.first == "!" { return open }
            if rest.first == "/" { rest = rest.dropFirst() }
            let name = rest.prefix { $0.isLetter || $0.isNumber }
            let after = rest.dropFirst(name.count).first
            if name.first?.isLetter == true, after == nil || after!.isWhitespace || after == "/" || after == ">" {
                return open
            }
            from = html.index(after: open)
        }
        return nil
    }

    /// The `>` that ends the tag, skipping any inside a quoted attribute value.
    private static func tagEnd(in tag: Substring) -> Substring.Index? {
        var quote: Character?
        for i in tag.indices {
            switch (tag[i], quote) {
            case (">", nil): return i
            case ("\"", nil), ("'", nil): quote = tag[i]
            case (let c, let q?) where c == q: quote = nil
            default: break
            }
        }
        return nil
    }

    // MARK: text

    private static func emitText(_ html: Substring, linked: Bool, into emit: (String) -> Void) {
        guard !html.isEmpty else { return }
        let text = decodeEntities(String(html)).replacing(whitespace, with: " ")
        guard !linked else { return emit(escape(text)) }
        var markdown = ""
        var last = text.startIndex
        for match in text.matches(of: bareURL) {
            var url = match.range
            while let end = text[url].last,
                  ".,;:!?]'\"".contains(end) || (end == ")" && unbalanced(text[url])) {
                url = url.lowerBound..<text.index(before: url.upperBound)
            }
            markdown += escape(String(text[last..<url.lowerBound]))
            markdown += "[\(escape(String(text[url])))](\(destination(String(text[url]))))"
            last = url.upperBound
        }
        emit(markdown + escape(String(text[last...])))
    }

    /// A closing paren with no opening one ends the sentence, not the address.
    private static func unbalanced(_ url: Substring) -> Bool {
        url.filter { $0 == ")" }.count > url.filter { $0 == "(" }.count
    }

    /// Backslash-escapes what inline Markdown would otherwise read as syntax,
    /// entities and inline HTML included.
    private static func escape(_ text: String) -> String {
        var out = ""
        for c in text {
            if "\\*_[]`~<&".contains(c) { out.append("\\") }
            out.append(c)
        }
        return out
    }

    private static func destination(_ url: String) -> String {
        var out = ""
        for c in url {
            switch c {
            case " ": out += "%20"
            case "(": out += "%28"
            case ")": out += "%29"
            case "\\": out += "%5C"
            case "<": out += "%3C"
            case ">": out += "%3E"
            default: out.append(c)
            }
        }
        return out
    }

    private static func webURL(fromAttributes tag: Substring) -> String? {
        guard let match = tag.firstMatch(of: href) else { return nil }
        let value = decodeEntities(String(match.output.1 ?? match.output.2 ?? match.output.3 ?? ""))
            .trimmingCharacters(in: .whitespaces)
        let lower = value.lowercased()
        guard lower.hasPrefix("https://") || lower.hasPrefix("http://") else { return nil }
        return destination(value)
    }

    /// Spaces trimmed from every line; at most one blank line in a row.
    private static func tidy(_ text: String) -> String {
        text.replacing(spaces, with: " ")
            .split(separator: "\n", omittingEmptySubsequences: false)
            .map { $0.trimmingCharacters(in: .whitespaces) }
            .joined(separator: "\n")
            .replacing(blankLines, with: "\n\n")
            .trimmingCharacters(in: .whitespacesAndNewlines)
    }

    // MARK: entities

    private static func decodeEntities(_ text: String) -> String {
        guard text.contains("&") else { return text }
        return text.replacing(entity) { match in
            let name = match.output.1
            if name.hasPrefix("#x") || name.hasPrefix("#X") {
                return UInt32(name.dropFirst(2), radix: 16).flatMap(Unicode.Scalar.init).map(String.init) ?? String(match.output.0)
            }
            if name.hasPrefix("#") {
                return UInt32(name.dropFirst()).flatMap(Unicode.Scalar.init).map(String.init) ?? String(match.output.0)
            }
            return named[name.lowercased()] ?? String(match.output.0)
        }
    }

    private static let named: [String: String] = [
        "amp": "&", "lt": "<", "gt": ">", "quot": "\"", "apos": "'", "nbsp": " ",
        "mdash": "—", "ndash": "–", "hellip": "…", "rsquo": "’", "lsquo": "‘", "rdquo": "”", "ldquo": "“",
    ]

    // MARK: patterns

    nonisolated(unsafe) private static let dropped =
        try! Regex(#"(?is)<!--.*?-->|<(script|style)\b[^>]*>.*?</\1\s*>"#)
    nonisolated(unsafe) private static let whitespace = try! Regex(#"\s+"#)
    nonisolated(unsafe) private static let spaces = try! Regex(#" {2,}"#)
    nonisolated(unsafe) private static let blankLines = try! Regex(#"\n{3,}"#)
    nonisolated(unsafe) private static let bareURL = try! Regex(#"(?i)https?://[^\s<>"]+"#)
    nonisolated(unsafe) private static let entity = try! Regex(#"&(#[0-9]+|#[xX][0-9a-fA-F]+|[a-zA-Z]+);"#, as: (Substring, Substring).self)
    nonisolated(unsafe) private static let href = try! Regex(
        #"(?i)(?:^|\s)href\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>]+))"#, as: (Substring, Substring?, Substring?, Substring?).self)
}
