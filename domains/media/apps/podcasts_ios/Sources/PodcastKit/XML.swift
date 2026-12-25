import Foundation
#if canImport(FoundationXML)
import FoundationXML
#endif

/// A minimal element tree; feeds and OPML are small enough to hold whole.
final class XMLElement {
    let name: String
    let attributes: [String: String]
    var children: [XMLElement] = []
    var text = ""

    init(name: String, attributes: [String: String]) {
        self.name = name
        self.attributes = attributes
    }

    func child(_ name: String) -> XMLElement? { children.first { $0.name == name } }
    func all(_ name: String) -> [XMLElement] { children.filter { $0.name == name } }

    /// The trimmed text of the named child, or nil when absent or blank.
    func value(_ name: String) -> String? {
        guard let text = child(name)?.text.trimmingCharacters(in: .whitespacesAndNewlines), !text.isEmpty else { return nil }
        return text
    }

    static func parse(_ data: Data) throws -> XMLElement {
        let builder = TreeBuilder()
        // Given whole, more than 10 MB is an error; a long listening history gets there.
        let parser = data.count < 9_000_000 ? XMLParser(data: data) : XMLParser(stream: InputStream(data: data))
        parser.delegate = builder
        parser.shouldResolveExternalEntities = false
        // Unclosed elements are a parse error on Apple platforms but not with
        // swift-corelibs-foundation; the open stack catches both.
        guard parser.parse(), builder.isComplete, let root = builder.root else {
            throw FeedError.malformed(parser.parserError.map { "\($0)" } ?? "no root element")
        }
        return root
    }
}

private final class TreeBuilder: NSObject, XMLParserDelegate {
    var root: XMLElement?
    private var stack: [XMLElement] = []
    var isComplete: Bool { root != nil && stack.isEmpty }

    func parser(_ parser: XMLParser, didStartElement name: String, namespaceURI: String?,
                qualifiedName: String?, attributes: [String: String] = [:]) {
        let element = XMLElement(name: name, attributes: attributes)
        if let parent = stack.last { parent.children.append(element) } else { root = element }
        stack.append(element)
    }

    func parser(_ parser: XMLParser, didEndElement name: String, namespaceURI: String?, qualifiedName: String?) {
        stack.removeLast()
    }

    func parser(_ parser: XMLParser, foundCharacters string: String) {
        stack.last?.text += string
    }

    func parser(_ parser: XMLParser, foundCDATA data: Data) {
        stack.last?.text += String(decoding: data, as: UTF8.self)
    }
}

extension URL {
    /// An absolute http(s) URL, or nil.
    init?(web string: String?) {
        guard let string = string?.trimmingCharacters(in: .whitespacesAndNewlines),
              let url = URL(string: string),
              let scheme = url.scheme?.lowercased(), scheme == "http" || scheme == "https",
              url.host != nil else { return nil }
        self = url
    }
}
