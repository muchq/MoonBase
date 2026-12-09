import Foundation

/// Where wrapped items go: left to right, each row as tall as its tallest.
/// An item too wide for any row still gets a row of its own.
enum FlowRows {
    static func frames(for sizes: [CGSize], width: CGFloat, spacing: CGFloat) -> [CGRect] {
        var frames: [CGRect] = []
        var x: CGFloat = 0
        var y: CGFloat = 0
        var rowHeight: CGFloat = 0
        for size in sizes {
            if x > 0, x + size.width > width {
                x = 0
                y += rowHeight + spacing
                rowHeight = 0
            }
            frames.append(CGRect(origin: CGPoint(x: x, y: y), size: size))
            x += size.width + spacing
            rowHeight = max(rowHeight, size.height)
        }
        return frames
    }
}

/// A chain's words, each with whether an arrow follows it. The arrow trails
/// its word, so a wrapped row ends with one and never starts with one.
enum ChainLinks {
    static func of(_ words: [String]) -> [(word: String, arrow: Bool)] {
        words.indices.map { (words[$0], $0 < words.count - 1) }
    }
}
