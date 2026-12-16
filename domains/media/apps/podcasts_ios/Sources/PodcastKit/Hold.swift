/// Holds actions while something is in their way, such as a menu still
/// animating shut, and runs them in order once nothing is. Holds nest: a menu
/// that opens while the last one closes keeps its actions until it closes too.
@MainActor public final class Hold {
    private var holds = 0
    private var pending: [() -> Void] = []

    public init() {}

    public func begin() { holds += 1 }

    public func run(_ action: @escaping () -> Void) {
        if holds > 0 { pending.append(action) } else { action() }
    }

    public func end() {
        holds = max(0, holds - 1)
        guard holds == 0 else { return }
        let actions = pending
        pending = []
        actions.forEach { $0() }
    }
}
