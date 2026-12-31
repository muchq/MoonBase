// Prints what is in the app's window, a line for each element: role|title|description|value. The
// window's own value is its size. Then says whether its first list is clear of its close button.
// Given a label, presses the button or checkbox that has it instead, or selects the row that says it, or fails
// if there is neither enabled.
// In Swift because AppleScript can't read SwiftUI's button labels.
import AppKit
import ApplicationServices

func attribute(_ name: String, of element: AXUIElement) -> CFTypeRef? {
    var value: CFTypeRef?
    AXUIElementCopyAttributeValue(element, name as CFString, &value)
    return value
}

func show(_ element: AXUIElement) {
    var fields = ["AXRole", "AXTitle", "AXDescription", "AXValue"].map { name in
        switch attribute(name, of: element) {
        case let text as String: text
        case let number as NSNumber: number.stringValue
        default: ""
        }
    }
    if fields[0] == "AXWindow", let value = attribute("AXSize", of: element) {
        var size = CGSize.zero
        AXValueGetValue(value as! AXValue, .cgSize, &size)
        fields[3] = "\(Int(size.width))x\(Int(size.height))"
    }
    print(fields.joined(separator: "|"))
    for child in attribute("AXChildren", of: element) as? [AXUIElement] ?? [] { show(child) }
}

func press(_ label: String, in element: AXUIElement) -> Bool {
    if let role = attribute("AXRole", of: element) as? String, ["AXButton", "AXCheckBox"].contains(role),
        ["AXTitle", "AXDescription"].contains(where: { attribute($0, of: element) as? String == label }),
        attribute("AXEnabled", of: element) as? Bool == true
    {
        // SwiftUI can report an error for a press that worked, such as one that closes
        // its own dialog. So whoever presses a button has to check what it did.
        let result = AXUIElementPerformAction(element, kAXPressAction as CFString)
        if result != .success { print("Pressing \(label) returned \(result.rawValue)") }
        return true
    }
    let children = attribute("AXChildren", of: element) as? [AXUIElement] ?? []
    if attribute("AXRole", of: element) as? String == "AXRow", children.contains(where: { says(label, $0) }) {
        return AXUIElementSetAttributeValue(element, kAXSelectedAttribute as CFString, kCFBooleanTrue) == .success
    }
    return children.contains { press(label, in: $0) }
}

func says(_ text: String, _ element: AXUIElement) -> Bool {
    attribute("AXValue", of: element) as? String == text
        || (attribute("AXChildren", of: element) as? [AXUIElement] ?? []).contains { says(text, $0) }
}

func frame(of element: AXUIElement) -> CGRect? {
    guard let position = attribute("AXPosition", of: element), let size = attribute("AXSize", of: element) else {
        return nil
    }
    var frame = CGRect.zero
    AXValueGetValue(position as! AXValue, .cgPoint, &frame.origin)
    AXValueGetValue(size as! AXValue, .cgSize, &frame.size)
    return frame
}

func first(_ role: String, in element: AXUIElement) -> AXUIElement? {
    if attribute("AXRole", of: element) as? String == role { return element }
    return (attribute("AXChildren", of: element) as? [AXUIElement] ?? []).lazy.compactMap { first(role, in: $0) }.first
}

func showList(in window: AXUIElement) {
    guard let button = attribute("AXCloseButton", of: window), let buttonFrame = frame(of: button as! AXUIElement),
        let list = first("AXScrollArea", in: window), let listFrame = frame(of: list)
    else { return }
    let isClear = !listFrame.intersects(buttonFrame)
    print("The list (\(listFrame)) is \(isClear ? "clear of" : "under") the close button (\(buttonFrame))")
}

let windows = NSRunningApplication.runningApplications(withBundleIdentifier: "com.muchq.installer").flatMap {
    attribute("AXWindows", of: AXUIElementCreateApplication($0.processIdentifier)) as? [AXUIElement] ?? []
}
if CommandLine.arguments.count > 1 {
    exit(windows.contains { press(CommandLine.arguments[1], in: $0) } ? 0 : 1)
}
windows.forEach(show)
windows.forEach(showList)
exit(windows.isEmpty ? 1 : 0)
