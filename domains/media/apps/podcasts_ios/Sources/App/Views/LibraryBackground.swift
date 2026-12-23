import Combine
import ImageIO
import PodcastKit
import SwiftUI
import UIKit

extension EnvironmentValues {
    @Entry var tabIsSelected = true
}

extension ColorScheme {
    var backgroundOverlay: Color { self == .light ? .white : .black }
}

struct LibraryBackground: View {
    @Environment(\.colorScheme) private var colorScheme
    let choice: Background
    @Environment(\.tabIsSelected) private var tabIsSelected
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @Environment(AppModel.self) private var model
    @State private var lowPower = ProcessInfo.processInfo.isLowPowerModeEnabled
    /// False while a pushed screen covers the library.
    @State private var onScreen = true
    /// `-reduceMotion`: UI tests can't switch the system setting.
    private static let forcedStill = ProcessInfo.processInfo.arguments.contains("-reduceMotion")

    private var still: Bool {
        Background.isStill(seen: Background.isSeen(active: scenePhase == .active, onScreen: onScreen && tabIsSelected, sheets: model.sheets),
                           lowPower: lowPower, reduceMotion: reduceMotion || Self.forcedStill)
    }

    var body: some View {
        ZStack {
            switch choice {
            case .none: Color.clear
            case .photo: PhotoBackground(framing: model.photoFraming, blur: model.backgroundLook.blur)
            case .fractal: FractalBackground(still: still, daylight: colorScheme == .light)
            case .landscape:
                LandscapeBackground(still: still, daylight: colorScheme == .light)
            case .space: SpaceBackground(still: still, daylight: colorScheme == .light)
            }
            if choice != .none {
                colorScheme.backgroundOverlay.opacity(model.backgroundLook.dim)
            }
        }
        .ignoresSafeArea()
        .onAppear { onScreen = true }
        .onDisappear { onScreen = false }
        .onReceive(NotificationCenter.default.publisher(for: .NSProcessInfoPowerStateDidChange)
            .receive(on: DispatchQueue.main)) { _ in
            lowPower = ProcessInfo.processInfo.isLowPowerModeEnabled
        }
        .accessibilityElement()
        .accessibilityLabel("Background")
        .accessibilityValue(choice.isAnimated && still ? "\(choice.rawValue), still" : choice.rawValue)
        .accessibilityIdentifier("library-background")
    }
}

extension View {
    /// The background chosen in Settings, behind a tab's list. Each tab has
    /// its own, held still while another tab shows.
    func tabBackground() -> some View { modifier(TabBackground()) }

    /// List rows, clear over a background so it shows through; the scrim keeps them readable.
    func rowsOverBackground() -> some View { modifier(RowsOverBackground()) }

    /// Holds the library's animation still while this sheet is up.
    func coversLibrary() -> some View { modifier(CoversLibrary()) }
}

private struct TabBackground: ViewModifier {
    @Environment(AppModel.self) private var model

    func body(content: Content) -> some View {
        let choice = model.background
        content
            .scrollContentBackground(choice == .none ? .automatic : .hidden)
            .background { LibraryBackground(choice: choice) }
    }
}

private struct RowsOverBackground: ViewModifier {
    @Environment(AppModel.self) private var model

    func body(content: Content) -> some View {
        content.listRowBackground(model.background == .none ? nil : Color.clear)
    }
}

private struct CoversLibrary: ViewModifier {
    @Environment(AppModel.self) private var model

    func body(content: Content) -> some View {
        content
            .onAppear { model.sheets += 1 }
            .onDisappear { model.sheets = max(0, model.sheets - 1) }
    }
}

/// Seconds on a clock that wraps daily, so the art's inputs stay small.
private func seconds(_ date: Date) -> Double {
    date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 86_400)
}

struct PhotoBackground: View {
    let framing: PhotoFraming
    let blur: Double
    @Environment(AppModel.self) private var model
    @State private var image: UIImage?

    var body: some View {
        GeometryReader { geometry in
            if let image {
                FramedPhoto(image: image, framing: framing, blur: blur, size: geometry.size)
            } else {
                Color.black
            }
        }
        .task(id: model.photoRevision) {
            let revision = model.photoRevision
            if let decoded = Self.decoded, decoded.revision == revision {
                image = decoded.image
            } else {
                image = await Self.load(model.backgroundPhoto)
                if let image { Self.decoded = (revision, image) }
            }
        }
    }

    /// One decoded copy for every tab: each is tens of megabytes.
    @MainActor private static var decoded: (revision: Int, image: UIImage)?

    static func load(_ photo: BackgroundPhoto) async -> UIImage? {
        await Task.detached(priority: .userInitiated) {
            photo.load().flatMap(screenSized).map(UIImage.init(cgImage:))
        }.value
    }

    /// No bigger than the screen needs; camera photos run to 48 MP.
    nonisolated static func screenSized(_ data: Data) -> CGImage? {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil) else { return nil }
        return CGImageSourceCreateThumbnailAtIndex(source, 0, [
            kCGImageSourceCreateThumbnailFromImageAlways: true,
            kCGImageSourceCreateThumbnailWithTransform: true,
            kCGImageSourceThumbnailMaxPixelSize: 2048,
        ] as CFDictionary)
    }

    /// The copy worth keeping: screen-sized JPEG, without the original's
    /// metadata (location included).
    nonisolated static func keepable(_ data: Data) async -> Data? {
        await Task.detached(priority: .userInitiated) {
            screenSized(data).flatMap { UIImage(cgImage: $0).jpegData(compressionQuality: 0.85) }
        }.value
    }
}

/// The photo as framed, filling `size`.
struct FramedPhoto: View {
    let image: UIImage
    let framing: PhotoFraming
    let blur: Double
    let size: CGSize

    var body: some View {
        let layout = framing.layout(image: (Double(image.size.width), Double(image.size.height)),
                                    in: (Double(size.width), Double(size.height)))
        Image(uiImage: image).resizable()
            .frame(width: layout.width, height: layout.height)
            .offset(x: layout.dx, y: layout.dy)
            .frame(width: size.width, height: size.height)
            .clipped()
            .blur(radius: blur, opaque: true)
    }
}

/// A small Julia frame, scaled up and softened; the shape drifts too slowly to need more than 15 fps.
private struct FractalBackground: View {
    let still: Bool
    let daylight: Bool
    nonisolated private static let columns = 120

    var body: some View {
        GeometryReader { geometry in
            TimelineView(.animation(minimumInterval: 1.0 / 15, paused: still)) { context in
                let t = seconds(context.date)
                let size = geometry.size
                let rows = max(1, Int((Double(Self.columns) * size.height / max(size.width, 1)).rounded()))
                if let frame = Self.image(Julia.render(width: Self.columns, height: rows, c: Julia.parameter(at: t), daylight: daylight),
                                          width: Self.columns, height: rows) {
                    Image(decorative: frame, scale: 1).resizable().interpolation(.high).blur(radius: 3)
                } else {
                    Color.black
                }
            }
        }
    }

    private static func image(_ pixels: [UInt8], width: Int, height: Int) -> CGImage? {
        guard let provider = CGDataProvider(data: Data(pixels) as CFData) else { return nil }
        return CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4,
                       space: CGColorSpaceCreateDeviceRGB(),
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue),
                       provider: provider, decode: nil, shouldInterpolate: true, intent: .defaultIntent)
    }
}

/// Both skies share the same parallax and motion controls.
private struct LandscapeBackground: View {
    let still: Bool
    let daylight: Bool

    // The white overlay softens these into pastels, from distant lilac to teal.
    nonisolated private static let morningRidges = [
        Color(red: 0.80, green: 0.57, blue: 0.76),
        Color(red: 0.59, green: 0.49, blue: 0.78),
        Color(red: 0.40, green: 0.48, blue: 0.75),
        Color(red: 0.26, green: 0.58, blue: 0.76),
        Color(red: 0.12, green: 0.64, blue: 0.68),
        Color(red: 0.04, green: 0.48, blue: 0.53),
    ]

    var body: some View {
        TimelineView(.animation(minimumInterval: 1.0 / 30, paused: still)) { context in
            let t = seconds(context.date)
            Canvas { canvas, size in
                guard size.width > 0 else { return }
                let frame = CGRect(origin: .zero, size: size)
                let sky = daylight
                    ? [Color(red: 0.28, green: 0.65, blue: 0.97), Color(red: 0.82, green: 0.72, blue: 0.97),
                       Color(red: 1, green: 0.62, blue: 0.57), Color(red: 1, green: 0.84, blue: 0.55)]
                    : [Color(red: 0.16, green: 0.12, blue: 0.32), Color(red: 0.93, green: 0.55, blue: 0.42)]
                canvas.fill(Path(frame), with: .linearGradient(Gradient(colors: sky),
                    startPoint: .zero, endPoint: CGPoint(x: 0, y: size.height * (daylight ? 0.5 : 0.6))))
                let sun = CGPoint(x: size.width * (daylight ? 0.74 : 0.68), y: size.height * (daylight ? 0.39 : 0.42))
                if daylight {
                    canvas.fill(Path(frame), with: .radialGradient(
                        Gradient(colors: [Color.orange.opacity(0.65), .clear]),
                        center: sun, startRadius: 38, endRadius: 140))
                }
                let disc = daylight ? Color(red: 1, green: 0.96, blue: 0.69) : Color(red: 1, green: 0.85, blue: 0.6).opacity(0.85)
                canvas.fill(Path(ellipseIn: CGRect(x: sun.x - 40, y: sun.y - 40, width: 80, height: 80)), with: .color(disc))
                for layer in Self.morningRidges.indices {
                    let depth = Double(layer) / Double(Self.morningRidges.count - 1)
                    let speed = 0.015 + 0.12 * depth * depth
                    let span = 2.4 - 1.4 * depth
                    let base = size.height * (0.5 + 0.38 * depth)
                    let rise = size.height * (0.1 + 0.16 * depth)
                    var ridge = Path()
                    ridge.move(to: CGPoint(x: 0, y: size.height))
                    for x in stride(from: 0.0, through: Double(size.width) + 4, by: 4) {
                        let u = x / Double(size.width) * span + t * speed
                        ridge.addLine(to: CGPoint(x: x, y: base - rise * Ridge.height(at: u, seed: layer)))
                    }
                    ridge.addLine(to: CGPoint(x: size.width, y: size.height))
                    ridge.closeSubpath()
                    if daylight {
                        let color = Self.morningRidges[layer]
                        canvas.fill(ridge, with: .linearGradient(
                            Gradient(colors: [color, color.mix(with: .white, by: 0.48)]),
                            startPoint: CGPoint(x: 0, y: base - rise * 0.65), endPoint: CGPoint(x: 0, y: base)))
                    } else {
                        let shade = 0.55 * (1 - depth)
                        canvas.fill(ridge, with: .color(Color(red: 0.08 + 0.5 * shade, green: 0.06 + 0.32 * shade, blue: 0.14 + 0.42 * shade)))
                    }
                }
            }
        }
    }
}

/// The dust lanes and shaded planet are baked offline. Only the stars and
/// moon move, so the nebula stays outside the animation timeline.
private struct SpaceBackground: View {
    let still: Bool
    let daylight: Bool
    // Bazel packages these as loose files in the main bundle. Load with
    // UIKit, as for podcast pastels, before handing the pixels to SwiftUI.
    private static let planet = UIImage(named: "SpacePlanet.png").map { Image(uiImage: $0) }

    nonisolated private static let stars = StarField.stars(count: 440, seed: 1843)

    var body: some View {
        ZStack {
            if let sky = UIImage(named: daylight ? "SpaceDay.jpg" : "SpaceNight.jpg") {
                Image(uiImage: sky).resizable()
            }
            let planet = Self.planet
            TimelineView(.animation(minimumInterval: 1.0 / 20, paused: still)) { context in
                let t = seconds(context.date)
                Canvas { canvas, size in
                    drawStars(in: &canvas, size: size, time: t)
                    let radius = min(size.width, size.height) * 0.15
                    canvas.translateBy(x: size.width * 0.57, y: size.height * 0.61)
                    canvas.rotate(by: .degrees(-24))
                    let moon = SpaceMoon.position(at: t)
                    let centre = CGPoint(x: moon.x * radius, y: moon.y * radius)
                    if !moon.inFront { drawMoon(in: &canvas, at: centre, radius: radius * 0.16) }
                    if let planet {
                        canvas.draw(planet, in: CGRect(
                            x: -2.25 * radius, y: -1.125 * radius, width: 4.5 * radius, height: 2.25 * radius))
                    }
                    if moon.inFront { drawMoon(in: &canvas, at: centre, radius: radius * 0.16) }
                }
            }
        }
    }

    private func drawMoon(in canvas: inout GraphicsContext, at centre: CGPoint, radius: CGFloat) {
        let disc = CGRect(x: centre.x - radius, y: centre.y - radius, width: 2 * radius, height: 2 * radius)
        canvas.fill(Path(ellipseIn: disc), with: .radialGradient(
            Gradient(colors: [.white, .cyan, .indigo, Color(red: 0.1, green: 0.05, blue: 0.3)]),
            center: CGPoint(x: centre.x - radius * 0.65, y: centre.y - radius * 0.36),
            startRadius: 0, endRadius: radius * 1.45))
    }

    private func drawStars(in canvas: inout GraphicsContext, size: CGSize, time: Double) {
        let side = max(size.width, size.height)
        for star in Self.stars {
            let p = star.position(at: time)
            let x = size.width / 2 + (p.x - 0.5) * side, y = size.height / 2 + (p.y - 0.5) * side
            guard (0...size.width).contains(x), (0...size.height).contains(y) else { continue }
            let brightness = star.brightness(at: time)
            let ink = daylight ? Color(red: 0.17, green: 0.05, blue: 0.58) : Color.white
            let r = star.size * 0.8
            let dot = CGRect(x: x - r, y: y - r, width: 2 * r, height: 2 * r)
            if star.size > 1.8 {
                let reach = r * (2 + 2 * brightness)
                var flare = Path()
                flare.move(to: CGPoint(x: x, y: y - reach))
                flare.addLine(to: CGPoint(x: x, y: y + reach))
                flare.move(to: CGPoint(x: x - reach, y: y))
                flare.addLine(to: CGPoint(x: x + reach, y: y))
                canvas.stroke(flare, with: .color(ink.opacity(brightness)), lineWidth: 0.9)
            }
            canvas.fill(Path(ellipseIn: dot), with: .color(ink.opacity(brightness)))
        }
    }
}
