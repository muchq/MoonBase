import SwiftUI

/// One of the eight drawn gradients, each in a light and a dark version.
struct PastelGradient: View {
    @Environment(AppModel.self) private var model
    @Environment(\.colorScheme) private var scheme
    let number: Int
    /// For UI tests: VoiceOver has nothing to say about it.
    let id: String

    var body: some View {
        let name = "Pastel\(number)" + (scheme == .dark ? "Dark" : "Light")
        if let image = UIImage(named: name) {
            Image(uiImage: image)
                .resizable()
                .accessibilityElement()
                .accessibilityIdentifier(id)
                .accessibilityValue(name)
                .accessibilityHidden(!model.isDemo)
        }
    }
}
