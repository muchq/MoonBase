import SwiftUI
#if os(iOS)
import LinkPresentation
import UIKit
#endif

struct DailyResultShareButton: View {
    let title: String
    let text: String

    #if os(iOS)
    @State private var showingSheet = false
    #endif

    var body: some View {
        #if os(iOS)
        Button { showingSheet = true } label: { label }
            .sheet(isPresented: $showingSheet) {
                DailyResultActivity(title: title, text: text) { showingSheet = false }
            }
        #else
        ShareLink(item: text, preview: SharePreview(title, image: Image("ShareIcon"))) { label }
        #endif
    }

    private var label: some View {
        Label("Share Result", systemImage: "square.and.arrow.up")
    }
}

#if os(iOS)
private struct DailyResultActivity: UIViewControllerRepresentable {
    let title: String
    let text: String
    let onDismiss: () -> Void

    func makeUIViewController(context: Context) -> UIActivityViewController {
        let item = DailyResultActivityItem(title: title, text: text)
        let controller = UIActivityViewController(activityItems: [item], applicationActivities: nil)
        controller.completionWithItemsHandler = { _, _, _, _ in onDismiss() }
        return controller
    }

    func updateUIViewController(_ controller: UIActivityViewController, context: Context) {}
}

private final class DailyResultActivityItem: NSObject, UIActivityItemSource {
    let title: String
    let text: String

    init(title: String, text: String) {
        self.title = title
        self.text = text
        super.init()
    }

    func activityViewControllerPlaceholderItem(_ activityViewController: UIActivityViewController) -> Any {
        text as NSString
    }

    func activityViewController(_ activityViewController: UIActivityViewController,
                                itemForActivityType activityType: UIActivity.ActivityType?) -> Any? {
        text as NSString
    }

    // Keep the artwork in the preview so Copy and Messages receive only the result text.
    func activityViewControllerLinkMetadata(_ activityViewController: UIActivityViewController) -> LPLinkMetadata? {
        let metadata = LPLinkMetadata()
        metadata.title = title
        if let artwork = UIImage(named: "ShareIcon") {
            metadata.iconProvider = NSItemProvider(object: artwork)
        }
        return metadata
    }
}
#endif
