/// Makes the real output when a sound first plays. Making it waits on iOS's
/// audio service, which kills the app if it doesn't answer: not at launch.
@MainActor
public final class LazySoundOutput: SoundOutput {
    public var configurationChanged: (() -> Void)? {
        didSet { output?.configurationChanged = configurationChanged }
    }

    private let make: @MainActor () -> SoundOutput
    private var output: SoundOutput?
    private var mix: SoundMix?
    private var gain: Float?

    public init(_ make: @escaping @MainActor () -> SoundOutput) {
        self.make = make
    }

    public func apply(_ mix: SoundMix) {
        self.mix = mix
        output?.apply(mix)
    }

    public func setGain(_ gain: Float) {
        self.gain = gain
        output?.setGain(gain)
    }

    public func start() throws { try (output ?? made()).start() }

    public func pause() { output?.pause() }

    private func made() -> SoundOutput {
        let new = make()
        new.configurationChanged = configurationChanged
        if let mix { new.apply(mix) }
        if let gain { new.setGain(gain) }
        output = new
        return new
    }
}
