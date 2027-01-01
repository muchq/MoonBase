import InstallerCore
import SwiftUI

/// The picture on a plug-in's About, or our own moon for one that is newer than this app.
struct PosterView: View {
    /// As poster_checks.cc has them, which checks that words there can be read.
    static let size = CGSize(width: 880, height: 560)
    static let words = CGRect(x: 40, y: 40, width: 332, height: 480)

    private static let all = Poster.all(in: Bundle.main.resourceURL!.appending(path: "Posters"))
        .compactMapValues { poster, picture in NSImage(data: picture).map { (poster: poster, picture: $0) } }

    static func poster(of plugin: String) -> Poster { all[Release.folder(of: plugin)]?.poster ?? .plain }

    let plugin: String
    var scale: CGFloat = 1

    var body: some View {
        Group {
            if let picture = Self.all[Release.folder(of: plugin)]?.picture {
                Image(nsImage: picture).resizable().interpolation(.high)
            } else {
                Image(nsImage: NSApp.applicationIconImage)
                    .resizable()
                    .interpolation(.high)
                    .frame(width: 320 * scale, height: 320 * scale)
                    .position(x: Self.subject * scale, y: Self.size.height / 2 * scale)
                    .background(Color(red: 0.11, green: 0.09, blue: 0.25))
            }
        }
        .frame(width: Self.size.width * scale, height: Self.size.height * scale)
        .accessibilityHidden(true)
    }

    /// How far across the middle of what the poster is of is, on every one.
    private static let subject: CGFloat = 634

    struct Thumbnail: View {
        let plugin: String

        var body: some View {
            let scale: CGFloat = 40 / 370
            PosterView(plugin: plugin, scale: scale)
                .offset(x: (PosterView.size.width / 2 - PosterView.subject) * scale)
                .frame(width: 40, height: 40)
                .clipShape(.rect(cornerRadius: 9))
        }
    }
}

extension Color {
    init(_ colour: Poster.Colour) { self.init(red: colour.red, green: colour.green, blue: colour.blue) }
}
