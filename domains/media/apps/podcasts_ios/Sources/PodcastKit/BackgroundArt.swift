import Foundation

/// A Julia set whose parameter circles slowly, so the shape morphs and returns.
public enum Julia {
    /// Seconds for the parameter to come back round.
    public static let period: Double = 600

    public static func parameter(at seconds: Double) -> (re: Double, im: Double) {
        let angle = 2 * Double.pi * seconds / period
        return (0.7885 * cos(angle), 0.7885 * sin(angle))
    }

    /// RGBA, row by row: escape time over the square [-1.6, 1.6] fitted to the
    /// frame's longer side. Daylight runs from mint through blue to coral.
    public static func render(width: Int, height: Int, c: (re: Double, im: Double),
                              iterations: Int = 48, daylight: Bool = false) -> [UInt8] {
        var pixels = [UInt8](repeating: 255, count: width * height * 4)
        let scale = 3.2 / Double(max(width, height))
        for y in 0..<height {
            // Sample pixel centres, so the frame stays symmetric through its middle.
            let im = (Double(y) + 0.5 - Double(height) / 2) * scale
            for x in 0..<width {
                let re = (Double(x) + 0.5 - Double(width) / 2) * scale
                let t = escape(re: re, im: im, c: c, iterations: iterations) / Double(iterations)
                let i = (y * width + x) * 4
                if daylight {
                    pixels[i] = UInt8(60 + 195 * t * t)
                    pixels[i + 1] = UInt8(210 - 125 * t)
                    pixels[i + 2] = UInt8(190 + 60 * sin(Double.pi * t) - 85 * t * t)
                } else {
                    pixels[i] = UInt8(min(255, 20 + 235 * t * t))
                    pixels[i + 1] = UInt8(min(255, 10 + 160 * t * t * t))
                    pixels[i + 2] = UInt8(min(255, 40 + 180 * sin(Double.pi * min(t * 1.4, 1))))
                }
            }
        }
        return pixels
    }

    /// Iterations before the point escapes, counted smoothly (`n + 1 - log2 ln|z|`)
    /// so neighbouring points differ by a fraction, not a whole step;
    /// `iterations` if it never escapes.
    public static func escape(re: Double, im: Double, c: (re: Double, im: Double), iterations: Int) -> Double {
        var (re, im) = (re, im)
        var n = 0
        while n < iterations, re * re + im * im < 256 {
            (re, im) = (re * re - im * im + c.re, 2 * re * im + c.im)
            n += 1
        }
        guard n < iterations else { return Double(iterations) }
        return min(Double(iterations), max(0, Double(n) + 1 - log2(0.5 * log(re * re + im * im))))
    }
}

/// Mountain ridgelines for the landscape flyover: smooth value noise in 0...1.
public enum Ridge {
    public static func height(at x: Double, seed: Int) -> Double {
        // Three octaves; their amplitudes sum to 1.
        0.57 * noise(x, seed) + 0.29 * noise(x * 2.1, seed &+ 101) + 0.14 * noise(x * 4.3, seed &+ 211)
    }

    private static func noise(_ x: Double, _ seed: Int) -> Double {
        let i = Int(x.rounded(.down))
        let f = x - Double(i)
        let s = f * f * (3 - 2 * f)
        return lattice(i, seed) * (1 - s) + lattice(i + 1, seed) * s
    }

    /// A fixed pseudo-random value in 0...1 for each whole step.
    private static func lattice(_ i: Int, _ seed: Int) -> Double {
        var h = UInt64(bitPattern: Int64(i)) &* 0x9E37_79B9_7F4A_7C15 ^ UInt64(bitPattern: Int64(seed)) &* 0xBF58_476D_1CE4_E5B9
        h ^= h >> 31
        h = h &* 0x94D0_49BB_1331_11EB
        h ^= h >> 29
        return Double(h >> 11) / Double(1 << 53)
    }
}

/// Stars for the deep-space time-lapse, turning slowly about the frame's centre.
public enum StarField {
    public struct Star: Equatable, Sendable {
        /// Distance from the centre, in frame sides.
        public let radius: Double
        public let angle: Double
        public let size: Double
        /// Where in its twinkle the star starts.
        public let phase: Double

        /// One turn per this many seconds.
        public static let turn: Double = 1_200

        public func position(at seconds: Double) -> (x: Double, y: Double) {
            let a = angle + 2 * Double.pi * seconds / Self.turn
            return (0.5 + radius * cos(a), 0.5 + radius * sin(a))
        }

        /// Brightness in 0.35...1.
        public func brightness(at seconds: Double) -> Double {
            0.675 + 0.325 * sin(phase + seconds * 0.8)
        }
    }

    public static func stars(count: Int, seed: UInt64) -> [Star] {
        var state = seed
        func next() -> Double {
            state = state &* 6_364_136_223_846_793_005 &+ 1_442_695_040_888_963_407
            return Double(state >> 11) / Double(1 << 53)
        }
        return (0..<count).map { _ in
            // Out to the corners of a square frame, evenly over its area.
            Star(radius: 0.5.squareRoot() * sqrt(next()), angle: 2 * Double.pi * next(),
                 size: 0.6 + 1.8 * next() * next(), phase: 2 * Double.pi * next())
        }
    }
}

/// Project a circular orbit onto the same tilted plane as the planet's rings.
/// Coordinates are in planet radii before the whole system rotates on screen.
public enum SpaceMoon {
    public static let period = 144.0

    public static func position(at seconds: Double) -> (x: Double, y: Double, inFront: Bool) {
        let angle = 2 * Double.pi * seconds / period
        let depth = sin(angle)
        return (2.65 * cos(angle), 2.65 * 0.29 * depth, depth >= 0)
    }
}
