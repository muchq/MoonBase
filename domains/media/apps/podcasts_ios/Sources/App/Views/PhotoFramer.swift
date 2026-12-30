import PodcastKit
import SwiftUI

/// Drag to move the background photo, pinch to zoom; dim and blur show as
/// the library will. Nothing is kept until Done.
struct PhotoFramer: View {
    @Environment(AppModel.self) private var model
    @Environment(\.dismiss) private var dismiss
    @Environment(\.colorScheme) private var colorScheme
    @State private var image: UIImage?
    @State private var framing = PhotoFraming()
    /// The gestures report totals; the framing moves by each step. A gesture
    /// the system cancels never ends, so a new start point resets the totals.
    @State private var dragged = CGSize.zero
    @State private var dragStart: CGPoint?
    @State private var pinched = 1.0
    @State private var pinchStart: CGPoint?

    var body: some View {
        NavigationStack {
            GeometryReader { geometry in
                ZStack {
                    if let image {
                        FramedPhoto(image: image, framing: framing, blur: model.backgroundLook.blur, size: geometry.size)
                    } else {
                        Color.black
                    }
                    colorScheme.backgroundOverlay.opacity(model.backgroundLook.dim)
                }
                .contentShape(Rectangle())
                .gesture(DragGesture()
                    .onChanged { value in
                        guard let image else { return }
                        if value.startLocation != dragStart { (dragStart, dragged) = (value.startLocation, .zero) }
                        let step = (dx: Double(value.translation.width - dragged.width),
                                    dy: Double(value.translation.height - dragged.height))
                        framing = framing.dragged(by: step, image: (Double(image.size.width), Double(image.size.height)),
                                                  in: (Double(geometry.size.width), Double(geometry.size.height)))
                        dragged = value.translation
                    }
                    .onEnded { _ in dragStart = nil })
                .simultaneousGesture(MagnifyGesture()
                    .onChanged { value in
                        if value.startLocation != pinchStart { (pinchStart, pinched) = (value.startLocation, 1) }
                        framing = framing.zoomed(by: value.magnification / pinched)
                        pinched = value.magnification
                    }
                    .onEnded { _ in pinchStart = nil })
            }
            .ignoresSafeArea()
            .accessibilityElement()
            .accessibilityLabel("Photo position")
            .accessibilityValue(String(format: "zoom %.1f, x %.2f, y %.2f", framing.zoom, framing.x, framing.y))
            .accessibilityIdentifier("photo-framer")
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button { dismiss() } label: { Text("Cancel").roomForButtonShapes() } }
                ToolbarItem(placement: .principal) { Button { framing = PhotoFraming() } label: { Text("Reset").roomForButtonShapes() } }
                ToolbarItem(placement: .confirmationAction) {
                    Button {
                        model.photoFraming = framing
                        dismiss()
                    } label: {
                        Text("Done").roomForButtonShapes()
                    }
                    .accessibilityIdentifier("framer-done")
                }
            }
            .task {
                framing = model.photoFraming
                image = await PhotoBackground.load(model.backgroundPhoto)
            }
        }
    }
}
