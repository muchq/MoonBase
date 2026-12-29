// TEMPORARY: reads each button's label through the Accessibility API.
import AppKit
import ApplicationServices

func get(_ element: AXUIElement, _ name: String) -> CFTypeRef? {
    var value: CFTypeRef?
    let result = AXUIElementCopyAttributeValue(element, name as CFString, &value)
    if result != .success && result != .noValue && result != .attributeUnsupported { print("  \(name): error \(result.rawValue)") }
    return value
}

func walk(_ element: AXUIElement) {
    if get(element, "AXRole") as? String == "AXButton" {
        let plain = get(element, "AXDescription") as? String
        let attributed = get(element, "AXAttributedDescription") as? NSAttributedString
        print("button title=\(get(element, "AXTitle") as? String ?? "-") plain=\(plain ?? "-") attributed=\(attributed?.string ?? "-")")
    }
    for child in get(element, "AXChildren") as? [AXUIElement] ?? [] { walk(child) }
}

print("trusted: \(AXIsProcessTrusted())")
for app in NSWorkspace.shared.runningApplications where app.bundleIdentifier == "com.muchq.installer" {
    let root = AXUIElementCreateApplication(app.processIdentifier)
    for window in get(root, "AXWindows") as? [AXUIElement] ?? [] { walk(window) }
}
