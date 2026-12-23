// Offline only. From podcasts_ios, compile with swiftc -O tools/DeepSpace.swift -o /tmp/space
// and run /tmp/space with ImageMagick on PATH.
import Foundation

typealias RGB = SIMD3<Double>

func clamp(_ x: Double) -> Double { min(1, max(0, x)) }
func mix(_ a: RGB, _ b: RGB, _ t: Double) -> RGB { a + (b - a) * clamp(t) }

func noise(_ x: Double, _ y: Double) -> Double {
    let i = Int(floor(x)), j = Int(floor(y))
    func sample(_ a: Int, _ b: Int) -> Double {
        var n = UInt64(bitPattern: Int64(a + b * 7919)) &* 0x9E3779B97F4A7C15
        n ^= n >> 31
        n &*= 0x94D049BB133111EB
        return Double(n >> 32) / 4294967296
    }
    func smooth(_ t: Double) -> Double { t * t * (3 - 2 * t) }
    let u = smooth(x - Double(i)), v = smooth(y - Double(j))
    let top = sample(i, j) * (1 - u) + sample(i + 1, j) * u
    let bottom = sample(i, j + 1) * (1 - u) + sample(i + 1, j + 1) * u
    return top * (1 - v) + bottom * v
}

func clouds(_ x: Double, _ y: Double) -> Double {
    var x = x, y = y, value = 0.0, weight = 0.5
    for _ in 0..<8 {
        value += weight * noise(x, y)
        (x, y) = (1.6 * x - 1.3 * y, 1.3 * x + 1.6 * y)
        weight *= 0.54
    }
    return value
}

// Warp the dust lanes around the bright spine of the nebula.
func sky(_ x: Double, _ y: Double, light: Bool) -> RGB {
    let u = clouds(3 * x, 3 * y)
    let v = clouds(4 * x + u, 4 * y - u)
    let dust = clouds(6 * x + 3 * v, 6 * y + 2 * u)
    let d = y + 0.83 * x - 1.35 + 0.72 * (v - 0.5) + 0.38 * (u - 0.5)
    let band = exp(-5 * d * d)
    let filaments = exp(-18 * abs(d + 0.42 * (dust - 0.5)))
    let base = light ? RGB(63, 143, 235) : RGB(5, 9, 40)
    let cold = light ? RGB(41, 239, 222) : RGB(14, 210, 255)
    let warm = light ? RGB(255, 131, 90) : RGB(255, 80, 129)
    let middle = light ? RGB(138, 61, 243) : RGB(99, 37, 225)
    let tint = mix(cold, warm, 1.7 * x + v - 0.85)
    let haze = mix(base, middle, 0.8 * band + u - 0.36)
    let cloud = mix(haze, tint, band * (dust * 2.3 - 0.64) + filaments * 0.4)
    return mix(cloud, RGB(255, 245, 205), filaments * (dust + 0.15))
}

// Orthographic view of a tilted gas giant. Compare depth with the ring plane
// to hide the rear arc and carry the planet's shadow across the outer rings.
func planet(_ x: Double, _ y: Double) -> (RGB, Double) {
    let tilt = 0.29
    let z = sqrt(max(0, 1 - x * x - y * y))
    let r = hypot(x, y / tilt)
    let ringZ = y * sqrt(1 - tilt * tilt) / tilt
    if (1.23...2.22).contains(r), z == 0 || ringZ > z {
        let gap = (1.79...1.87).contains(r) || (2.09...2.12).contains(r)
        let ice = mix(RGB(255, 170, 80), RGB(255, 247, 190), noise(140 * r, 0))
        // Project onto the light ray and test the closest point against the sphere.
        let along = (0.85 * x + 0.47 * y - 0.24 * ringZ) / (0.85 * 0.85 + 0.47 * 0.47 + 0.24 * 0.24)
        let shade = along > 0 && hypot(hypot(x - along * 0.85, y - along * 0.47), ringZ + along * 0.24) < 1
        return (shade ? RGB(74, 55, 129) : ice, gap ? 0.09 : 0.55 + 0.45 * noise(65 * r, 11))
    }
    if z == 0 { return (RGB.zero, 0) }
    let latitude = y * sqrt(1 - tilt * tilt) - z * tilt + 0.025 * noise(7 * x, 13 * y)
    let stripe = 0.65 * noise(latitude * 9, 2) + 0.35 * noise(latitude * 65, 5)
    let gas = mix(RGB(234, 64, 85), RGB(255, 241, 148), stripe * 1.3)
    let sun = -0.85 * x - 0.47 * y + 0.24 * z
    let surface = mix(RGB(40, 22, 110), gas, sun * 1.35 + stripe * 0.25)
    return (mix(surface, RGB(255, 224, 177), pow(1 - z, 3)), 1)
}

func render(_ name: String, width: Int, height: Int, alpha: Bool,
            pixel: (Double, Double) -> (RGB, Double)) throws {
    var data = Data()
    for y in 0..<height {
        for x in 0..<width {
            let (color, opacity) = pixel((Double(x) + 0.5) / Double(width), (Double(y) + 0.5) / Double(height))
            for i in 0..<3 { data.append(UInt8(clamping: Int(color[i].rounded()))) }
            if alpha { data.append(UInt8((opacity * 255).rounded())) }
        }
    }
    let process = Process()
    process.executableURL = URL(fileURLWithPath: "/usr/bin/env")
    let output = "Sources/Resources/Space" + name + (alpha ? ".png" : ".jpg")
    process.arguments = ["convert", "-size", "\(width)x\(height)", "-depth", "8",
                         alpha ? "rgba:-" : "rgb:-", "-strip", "-quality", "91", output]
    let pipe = Pipe()
    process.standardInput = pipe
    try process.run()
    try pipe.fileHandleForWriting.write(contentsOf: data)
    try pipe.fileHandleForWriting.close()
    process.waitUntilExit()
    precondition(process.terminationStatus == 0, output)
}

for light in [false, true] {
    try render(light ? "Day" : "Night", width: 768, height: 1536, alpha: false) { x, y in
        (sky(x, 2 * y, light: light), 1)
    }
}
try render("Planet", width: 1080, height: 540, alpha: true) { x, y in
    planet((x - 0.5) * 4.5, (y - 0.5) * 2.25)
}
