// Offline only. Run from podcasts_ios with Swift and ImageMagick installed:
// swift tools/Pastels.swift
import Foundation

let palettes = [
    [0xffb7c5, 0xffdbac, 0xfff6da, 0xe4d3ff, 0xc7e6fc],
    [0x9ee6e3, 0xc2d3ff, 0xf0ffff, 0xbeefda, 0xffefbb],
    [0xc6b8ff, 0xf6c1e5, 0xffeaea, 0xbeddfa, 0xe8d8fe],
    [0xffd98e, 0xffbdaa, 0xfff6df, 0xd1efcc, 0xa4e2dc],
    [0xb5ccff, 0xa6eff5, 0xe2f0ff, 0xebcffa, 0xffd6db],
    [0xc2edb2, 0xfff2ab, 0xffe4d9, 0xffc7d4, 0xf8ebce],
    [0xf6bbee, 0xbfc4ff, 0xdceaff, 0xabebda, 0xeef5cd],
    [0xffc2a9, 0xafe5da, 0xfff0c6, 0xc8d8ff, 0xe9c5f5],
]
let centers = [(0.04, 0.03), (0.9, 0.09), (0.27, 0.45), (0.96, 0.64), (0.13, 0.96)]

// Blend five soft pools of color along a curved path. The gradients have
// no sharp edges, so a small texture can stretch to any phone or orientation.
for (index, palette) in palettes.enumerated() {
    let phase = Double(index)
    for mode in ["Light", "Dark"] {
        var pixels = Data("P6\n128 256\n255\n".utf8)
        for y in 0..<256 {
            for x in 0..<128 {
                var u = Double(index.isMultiple(of: 2) ? x : 127 - x) / 127
                var v = Double(y) / 255
                u += 0.21 * sin(v * 7 + phase)
                v += 0.09 * cos(u * 3.2 + phase * 0.8)
                let weights = centers.map { point in
                    let dx = u - point.0, dy = v - point.1
                    return exp(-3.1 * dx * dx - 14 * dy * dy)
                }
                let total = weights.reduce(0, +)
                for channel in 0..<3 {
                    var value = 0.0
                    for (color, weight) in zip(palette, weights) {
                        value += weight * Double((color >> (16 - 8 * channel)) & 255)
                    }
                    value /= total
                    if mode == "Dark" {
                        value = 16 + max(0, value - 175) * (0.70 - 0.36 * v) + Double(channel) * 6
                    }
                    pixels.append(UInt8(value.rounded()))
                }
            }
        }
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/env")
        let output = "Sources/Resources/Pastel\(index + 1)\(mode).png"
        process.arguments = ["convert", "ppm:-", "-strip", "PNG24:" + output]
        let pipe = Pipe()
        process.standardInput = pipe
        try process.run()
        try pipe.fileHandleForWriting.write(contentsOf: pixels)
        try pipe.fileHandleForWriting.close()
        process.waitUntilExit()
        precondition(process.terminationStatus == 0, output)
    }
}
