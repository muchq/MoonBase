import Foundation

/// A word in a finished chain, as a link that opens its definition.
enum DefinitionLink {
    static let scheme = "wordchains-define"

    static func url(for word: String) -> URL? {
        var components = URLComponents()
        components.scheme = scheme
        components.path = word.lowercased()
        return components.url
    }

    static func word(in url: URL) -> String? {
        guard url.scheme == scheme,
              let word = URLComponents(url: url, resolvingAgainstBaseURL: false)?.path,
              !word.isEmpty else { return nil }
        return word
    }

    /// The chain as it reads on screen, each word a link and the arrows not.
    static func chain(_ words: [String]) -> AttributedString {
        var text = AttributedString()
        for (index, word) in words.enumerated() {
            if index > 0 { text += AttributedString(" → ") }
            var link = AttributedString(word)
            link.link = url(for: word)
            text += link
        }
        return text
    }
}
