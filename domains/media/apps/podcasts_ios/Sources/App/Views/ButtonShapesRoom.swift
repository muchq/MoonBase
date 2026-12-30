import SwiftUI

extension View {
    /// For the text of a button in the top bar, or an `EditButton`. Button
    /// Shapes underlines the text, and the button leaves the line almost
    /// touching its edges.
    func roomForButtonShapes() -> some View { modifier(ButtonShapesRoom()) }
}

private struct ButtonShapesRoom: ViewModifier {
    @Environment(\.accessibilityShowButtonShapes) private var shapes
    /// `-buttonShapes`: UI tests can't switch the system setting.
    private static let forced = ProcessInfo.processInfo.arguments.contains("-buttonShapes")

    func body(content: Content) -> some View {
        content.padding(.horizontal, shapes || Self.forced ? 8 : 0)
    }
}
