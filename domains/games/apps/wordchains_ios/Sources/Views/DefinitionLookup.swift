import SwiftUI
#if os(iOS)
import UIKit
#endif

extension View {
    /// Tapping a `DefinitionLink` in this view opens the system dictionary's
    /// entry for its word over the screen; Done comes back. Other links open
    /// as usual.
    func definesChainWords() -> some View {
        #if os(iOS)
        environment(\.openURL, OpenURLAction { url in
            guard let word = DefinitionLink.word(in: url) else { return .systemAction }
            MainActor.assumeIsolated { showDefinition(of: word) }
            return .handled
        })
        #else
        self
        #endif
    }
}

#if os(iOS)
/// Presented by UIKit rather than a SwiftUI sheet: the dictionary dismisses
/// itself on Done, which would leave a sheet's binding stale.
@MainActor
private func showDefinition(of word: String) {
    let windows = UIApplication.shared.connectedScenes.compactMap { $0 as? UIWindowScene }.flatMap(\.windows)
    guard var top = windows.first(where: \.isKeyWindow)?.rootViewController else { return }
    while let presented = top.presentedViewController { top = presented }
    top.present(UIReferenceLibraryViewController(term: word), animated: true)
}
#endif
