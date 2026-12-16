/// Holds actions while something is in their way, such as a menu still
/// animating shut, and runs them in order once it is not.
@MainActor public final class Hold {
    private var held = false
    private var pending: [() -> Void] = []

    public init() {}

    public func begin() { held = true }

    public func run(_ action: @escaping () -> Void) {
        if held { pending.append(action) } else { action() }
    }

    public func end() {
        held = false
        let actions = pending
        pending = []
        actions.forEach { $0() }
    }
}
