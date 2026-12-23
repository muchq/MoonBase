import SwiftUI

/// A sheet's way out: a back chevron at the top left, the same on every sheet.
struct SheetBack: ToolbarContent {
    let label: String
    let id: String
    let action: () -> Void

    var body: some ToolbarContent {
        ToolbarItem(placement: .topBarLeading) {
            Button(label, systemImage: "chevron.left", action: action)
                .accessibilityIdentifier(id)
        }
    }
}
