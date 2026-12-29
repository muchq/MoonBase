// Prints what is in the app's window, a line for each element: role|title|description|value.
// Given a label, presses the button that has it instead, or fails if none can be pressed.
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

func press(_ label: String, in element: AXUIElement) -> Bool {
    if attribute("AXRole", of: element) as? String == "AXButton",
        ["AXTitle", "AXDescription"].contains(where: { attribute($0, of: element) as? String == label }),
        attribute("AXEnabled", of: element) as? Bool == true
    {
        let result = AXUIElementPerformAction(element, kAXPressAction as CFString)
        if result != .success { print("Pressing \(label) returned \(result.rawValue)") }
        // The second is for a button that takes its window away before it can answer.
        // Whoever presses it has to check what it did.
        return result == .success || result == .cannotComplete
    }
    return (attribute("AXChildren", of: element) as? [AXUIElement] ?? []).contains { press(label, in: $0) }
}

let windows = NSRunningApplication.runningApplications(withBundleIdentifier: "com.muchq.installer").flatMap {
    attribute("AXWindows", of: AXUIElementCreateApplication($0.processIdentifier)) as? [AXUIElement] ?? []
}
if CommandLine.arguments.count > 1 {
    exit(windows.contains { press(CommandLine.arguments[1], in: $0) } ? 0 : 1)
}
windows.forEach(show)
exit(windows.isEmpty ? 1 : 0)
