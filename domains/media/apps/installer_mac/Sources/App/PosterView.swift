import InstallerCore
import SwiftUI

/// The picture on a plug-in's About, or our own moon for one that is newer than this app.
struct PosterView: View {
    /// As poster_checks.cc has them, which checks that words there can be read.
    static let size = CGSize(width: 880, height: 560)
    static let words = CGRect(x: 40, y: 40, width: 332, height: 480)

    private static let all = Poster.all(in: Bundle.main.resourceURL!.appending(path: "Posters"))
        .compactMapValues { poster, picture in NSImage(data: picture).map { (poster: poster, picture: $0) } }

    static func poster(of plugin: String) -> Poster { all[plugin.lowercased()]?.poster ?? .plain }

    let plugin: String

    var body: some View {
        Group {
            if let picture = Self.all[plugin.lowercased()]?.picture {
                Image(nsImage: picture).resizable()
            } else {
                Image(nsImage: NSApp.applicationIconImage)
                    .resizable()
                    .frame(width: 320, height: 320)
                    .position(x: 634, y: 280)
                    .background(Color(red: 0.11, green: 0.09, blue: 0.25))
            }
        }
        .frame(width: Self.size.width, height: Self.size.height)
        .accessibilityHidden(true)
    }

    /// What the poster is of, which is in the same place on each.
    struct Thumbnail: View {
        let plugin: String

        var body: some View {
            let scale = 40.0 / 370
            PosterView(plugin: plugin)
                .scaleEffect(scale)
                .offset(x: (PosterView.size.width / 2 - 634) * scale)
                .frame(width: 40, height: 40)
                .clipShape(.rect(cornerRadius: 9))
        }
    }
}

extension Color {
    init(_ colour: Poster.Colour) { self.init(red: colour.red, green: colour.green, blue: colour.blue) }
}
