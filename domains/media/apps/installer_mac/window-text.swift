// Prints what is in the app's window, a line for each element: role|title|description|value.
// In Swift because AppleScript can't read SwiftUI's button labels.
import AppKit
import ApplicationServices

func attribute(_ name: String, of element: AXUIElement) -> CFTypeRef? {
    var value: CFTypeRef?
    AXUIElementCopyAttributeValue(element, name as CFString, &value)
    return value
}

func show(_ element: AXUIElement) {
    let fields = ["AXRole", "AXTitle", "AXDescription", "AXValue"].map { name in
        switch attribute(name, of: element) {
        case let text as String: text
        case let number as NSNumber: number.stringValue
        default: ""
        }
    }
    print(fields.joined(separator: "|"))
    for child in attribute("AXChildren", of: element) as? [AXUIElement] ?? [] { show(child) }
}

let windows = NSRunningApplication.runningApplications(withBundleIdentifier: "com.muchq.installer").flatMap {
    attribute("AXWindows", of: AXUIElementCreateApplication($0.processIdentifier)) as? [AXUIElement] ?? []
}
windows.forEach(show)
exit(windows.isEmpty ? 1 : 0)
