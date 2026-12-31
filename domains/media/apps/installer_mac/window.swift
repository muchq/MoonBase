// Prints what is in the app's window, a line for each element: role|title|description|value. The
// window's own value is its size.
// Given a label, presses the button, checkbox or menu item that has it instead, or selects the row that says it, or fails
// if there is neither enabled.
// Given --scroll and a number from 0 to 1, scrolls the list that far, and prints where the window is: x,y. Fails
// if 1 doesn't show all of the last row.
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
    if let role = attribute("AXRole", of: element) as? String, ["AXButton", "AXCheckBox", "AXMenuButton", "AXMenuItem"].contains(role),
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

func first(_ role: String, in element: AXUIElement) -> AXUIElement? {
    if attribute("AXRole", of: element) as? String == role { return element }
    return (attribute("AXChildren", of: element) as? [AXUIElement] ?? []).lazy.compactMap { first(role, in: $0) }.first
}

func frame(of element: AXUIElement) -> CGRect {
    var frame = CGRect.zero
    if let position = attribute("AXPosition", of: element), let size = attribute("AXSize", of: element) {
        AXValueGetValue(position as! AXValue, .cgPoint, &frame.origin)
        AXValueGetValue(size as! AXValue, .cgSize, &frame.size)
    }
    return frame
}

func scroll(to value: Double, in window: AXUIElement) -> Bool {
    guard let list = first("AXScrollArea", in: window), let bar = attribute("AXVerticalScrollBar", of: list),
        let outline = first("AXOutline", in: list)
    else { return false }
    // The list guesses how tall its rows are until it has shown them, so the end can move.
    for _ in 1...10 {
        AXUIElementSetAttributeValue(bar as! AXUIElement, kAXValueAttribute as CFString, value as CFNumber)
        usleep(200_000)
    }
    let origin = frame(of: window).origin
    print("\(Int(origin.x)),\(Int(origin.y))")
    guard value == 1 else { return true }
    guard let last = (attribute("AXRows", of: outline) as? [AXUIElement])?.last else { return false }
    let (row, area) = (frame(of: last), frame(of: list))
    FileHandle.standardError.write(Data("The last row is at \(row), in \(area)\n".utf8))
    return row.height > 0 && row.maxY <= area.maxY
}

let windows = NSRunningApplication.runningApplications(withBundleIdentifier: "com.muchq.installer").flatMap {
    attribute("AXWindows", of: AXUIElementCreateApplication($0.processIdentifier)) as? [AXUIElement] ?? []
}
if CommandLine.arguments.count == 3, CommandLine.arguments[1] == "--scroll", let value = Double(CommandLine.arguments[2]) {
    exit(windows.contains { scroll(to: value, in: $0) } ? 0 : 1)
}
if CommandLine.arguments.count > 1 {
    exit(windows.contains { press(CommandLine.arguments[1], in: $0) } ? 0 : 1)
}
windows.forEach(show)
exit(windows.isEmpty ? 1 : 0)
