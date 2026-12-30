import SwiftUI

extension View {
    /// For the text of a button at either end of the top bar. Button Shapes
    /// underlines the text, and the button leaves the line almost touching its
    /// edges. An `EditButton` makes its own room.
    func roomForButtonShapes() -> some View { modifier(ButtonShapesRoom()) }
}

private struct ButtonShapesRoom: ViewModifier {
    @Environment(\.accessibilityShowButtonShapes) private var shapes
    /// `-buttonShapes` or `-noButtonShapes`: UI tests can't switch the system setting.
    private static let forced: Bool? = {
        let arguments = ProcessInfo.processInfo.arguments
        return arguments.contains("-buttonShapes") ? true : arguments.contains("-noButtonShapes") ? false : nil
    }()

    func body(content: Content) -> some View {
        content.padding(.horizontal, Self.forced ?? shapes ? 8 : 0)
    }
}
