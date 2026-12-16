import Foundation

/// A color of noise, by how its power falls off with pitch.
public enum NoiseColor: String, CaseIterable, Identifiable, Sendable {
    /// Even at every pitch: hiss.
    case white
    /// Halving with each octave up: rain.
    case pink
    /// Quartering with each octave up: a low rumble, like surf.
    case brown

    public var id: Self { self }
    public var name: String { rawValue.capitalized }
}

/// Noise samples in -1...1, from a seed, so tests hear the same noise twice.
/// Allocation-free: it runs on the audio thread.
public struct NoiseGenerator: Sendable {
    public let color: NoiseColor

    public init(color: NoiseColor, seed: UInt64 = 0x9E37_79B9_7F4A_7C15) {
        self.color = color
        state = seed
    }

    public mutating func next() -> Float {
        let w = white()
        let sample: Float
        switch color {
        case .white:
            sample = w * 0.25
        case .pink:
            // Paul Kellet's three-pole approximation of a -3 dB/octave slope.
            b0 = 0.99765 * b0 + w * 0.0990460
            b1 = 0.96300 * b1 + w * 0.2965164
            b2 = 0.57000 * b2 + w * 1.0526913
            sample = (b0 + b1 + b2 + w * 0.1848) * 0.11
        case .brown:
            // A running sum that leaks back toward zero, so it can't drift off.
            b0 = (b0 + 0.02 * w) / 1.02
            sample = b0 * 3.5
        }
        return min(max(sample, -1), 1)
    }

    /// SplitMix64, as an even value in -1..<1.
    private mutating func white() -> Float {
        state &+= 0x9E37_79B9_7F4A_7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58_476D_1CE4_E5B9
        z = (z ^ (z >> 27)) &* 0x94D0_49BB_1331_11EB
        z ^= z >> 31
        return Float(z >> 40) / Float(1 << 23) - 1
    }

    private var state: UInt64
    private var b0: Float = 0, b1: Float = 0, b2: Float = 0
}

/// How loud each color is, 0 for off.
public struct SoundMix: Equatable, Sendable {
    public private(set) var levels: [NoiseColor: Float] = [:]

    public init(_ levels: [NoiseColor: Float] = [:]) {
        for (color, level) in levels { set(color, to: level) }
    }

    public func level(_ color: NoiseColor) -> Float { levels[color] ?? 0 }

    public mutating func set(_ color: NoiseColor, to level: Float) {
        // A level read back from a damaged setting can be NaN, which min/max pass through.
        levels[color] = level.isFinite ? min(max(level, Self.levels.lowerBound), Self.levels.upperBound) : 0
    }

    public var isSilent: Bool { NoiseColor.allCases.allSatisfy { level($0) == 0 } }

    public static let levels: ClosedRange<Float> = 0...1
}

extension Library {
    public func soundMix() throws -> SoundMix {
        var mix = SoundMix()
        for pair in (try setting(Self.soundMixKey) ?? "").split(separator: ",") {
            let parts = pair.split(separator: "=")
            guard parts.count == 2, let color = NoiseColor(rawValue: String(parts[0])),
                  let level = Float(parts[1]) else { continue }
            mix.set(color, to: level)
        }
        return mix
    }

    public func setSoundMix(_ mix: SoundMix) throws {
        let saved = NoiseColor.allCases.filter { mix.level($0) > 0 }.map { "\($0.rawValue)=\(mix.level($0))" }
        try setSetting(Self.soundMixKey, to: saved.isEmpty ? nil : saved.joined(separator: ","))
    }

    private static let soundMixKey = "sound_mix"
}

/// Whether the sound machine plays, across a call, Siri or an alarm. Like an
/// episode: what was playing comes back if iOS says so; what was stopped stays stopped.
public struct SoundPlayback: Equatable, Sendable {
    public private(set) var isPlaying = false
    public private(set) var timer: SoundTimer?
    private var resumeAfterInterruption = false

    public init() {}

    public mutating func play() { isPlaying = true }

    /// Also ends the timer: stopped by hand, there's nothing left for it to stop.
    public mutating func stop() {
        isPlaying = false
        resumeAfterInterruption = false
        timer = nil
    }

    public mutating func interruptionBegan() {
        guard isPlaying else { return }
        isPlaying = false
        resumeAfterInterruption = true
    }

    public mutating func interruptionEnded(shouldResume: Bool) {
        if shouldResume, resumeAfterInterruption { isPlaying = true }
        resumeAfterInterruption = false
    }

    /// A timer from now, or none.
    public mutating func setTimer(minutes: Int?, now: Date) {
        timer = minutes.map { SoundTimer(minutes: $0, from: now) }
    }

    /// The volume for now: the timer's fade, or full without one. Once the
    /// timer runs out, the sound stops.
    public mutating func gain(at now: Date) -> Float {
        guard let timer else { return 1 }
        if timer.remaining(at: now) == 0 { stop() }
        return timer.gain(at: now)
    }
}

/// Stops the sound machine after a while, fading out over the last minute.
public struct SoundTimer: Equatable, Sendable {
    public static let minutes = [15, 30, 45, 60, 90]
    public let deadline: Date

    static let fade: TimeInterval = 60

    public init(minutes: Int, from now: Date) {
        deadline = now.addingTimeInterval(TimeInterval(minutes * 60))
    }

    /// Full until the last minute, then down to silence. Squared, since a
    /// straight line in amplitude sounds like it drops off at the end.
    public func gain(at now: Date) -> Float {
        let left = min(remaining(at: now) / Self.fade, 1)
        return Float(left * left)
    }

    public func remaining(at now: Date) -> TimeInterval {
        max(0, deadline.timeIntervalSince(now))
    }
}
