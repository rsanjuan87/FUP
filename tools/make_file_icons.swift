// Draws the document icons of the two file types FUP installs (.apk and .aab) and writes, into the
// output folder: apk.iconset, aab.iconset (for `iconutil -c icns`) and 256 px PNGs for Linux.
//
// Usage: swiftc -O tools/make_file_icons.swift -o /tmp/fup_file_icons && /tmp/fup_file_icons app/imgs/file_types
import AppKit

struct Style { let label: String; let top: NSColor; let bottom: NSColor }
let styles: [(String, Style)] = [
    ("apk", Style(label: "APK", top: NSColor(srgbRed: 0.24, green: 0.80, blue: 0.47, alpha: 1), bottom: NSColor(srgbRed: 0.10, green: 0.56, blue: 0.30, alpha: 1))),
    ("aab", Style(label: "AAB", top: NSColor(srgbRed: 0.33, green: 0.62, blue: 0.98, alpha: 1), bottom: NSColor(srgbRed: 0.16, green: 0.36, blue: 0.80, alpha: 1))),
]

/// The page, drawn in a 1024 x 1024 space.
func draw(_ style: Style) {
    let page = NSRect(x: 176, y: 72, width: 672, height: 880)
    let fold: CGFloat = 190
    let path = NSBezierPath()
    path.move(to: NSPoint(x: page.minX + 36, y: page.minY))
    path.line(to: NSPoint(x: page.maxX - 36, y: page.minY))
    path.curve(to: NSPoint(x: page.maxX, y: page.minY + 36), controlPoint1: NSPoint(x: page.maxX - 14, y: page.minY), controlPoint2: NSPoint(x: page.maxX, y: page.minY + 14))
    path.line(to: NSPoint(x: page.maxX, y: page.maxY - fold))
    path.line(to: NSPoint(x: page.maxX - fold, y: page.maxY))
    path.line(to: NSPoint(x: page.minX + 36, y: page.maxY))
    path.curve(to: NSPoint(x: page.minX, y: page.maxY - 36), controlPoint1: NSPoint(x: page.minX + 14, y: page.maxY), controlPoint2: NSPoint(x: page.minX, y: page.maxY - 14))
    path.line(to: NSPoint(x: page.minX, y: page.minY + 36))
    path.curve(to: NSPoint(x: page.minX + 36, y: page.minY), controlPoint1: NSPoint(x: page.minX, y: page.minY + 14), controlPoint2: NSPoint(x: page.minX + 14, y: page.minY))
    path.close()

    NSGraphicsContext.saveGraphicsState()
    let shadow = NSShadow()
    shadow.shadowColor = NSColor(white: 0, alpha: 0.28)
    shadow.shadowBlurRadius = 28
    shadow.shadowOffset = NSSize(width: 0, height: -12)
    shadow.set()
    NSColor.white.setFill()
    path.fill()
    NSGraphicsContext.restoreGraphicsState()
    NSGradient(starting: NSColor.white, ending: NSColor(white: 0.93, alpha: 1))!.draw(in: path, angle: 270)
    NSColor(white: 0, alpha: 0.14).setStroke()
    path.lineWidth = 3
    path.stroke()

    // Folded corner.
    let corner = NSBezierPath()
    corner.move(to: NSPoint(x: page.maxX - fold, y: page.maxY))
    corner.line(to: NSPoint(x: page.maxX - fold, y: page.maxY - fold + 34))
    corner.curve(to: NSPoint(x: page.maxX - fold + 34, y: page.maxY - fold), controlPoint1: NSPoint(x: page.maxX - fold, y: page.maxY - fold + 12), controlPoint2: NSPoint(x: page.maxX - fold + 12, y: page.maxY - fold))
    corner.line(to: NSPoint(x: page.maxX, y: page.maxY - fold))
    corner.close()
    NSGradient(starting: NSColor(white: 0.97, alpha: 1), ending: NSColor(white: 0.82, alpha: 1))!.draw(in: corner, angle: 315)
    NSColor(white: 0, alpha: 0.14).setStroke()
    corner.lineWidth = 3
    corner.stroke()

    // Android head: a half disc, two antennae and two eyes.
    let center = NSPoint(x: 512, y: 560)
    let radius: CGFloat = 170
    let head = NSBezierPath()
    head.appendArc(withCenter: center, radius: radius, startAngle: 0, endAngle: 180)
    head.close()
    style.bottom.setFill()
    head.fill()
    style.bottom.setStroke()
    for sign in [CGFloat(-1), CGFloat(1)] {
        let antenna = NSBezierPath()
        antenna.move(to: NSPoint(x: center.x + sign * 96, y: center.y + 120))
        antenna.line(to: NSPoint(x: center.x + sign * 142, y: center.y + 206))
        antenna.lineWidth = 22
        antenna.lineCapStyle = .round
        antenna.stroke()
    }
    NSColor.white.setFill()
    for sign in [CGFloat(-1), CGFloat(1)] {
        NSBezierPath(ovalIn: NSRect(x: center.x + sign * 78 - 20, y: center.y + 56, width: 40, height: 40)).fill()
    }

    // Label band.
    let band = NSRect(x: page.minX, y: page.minY + 70, width: page.width, height: 190)
    NSGradient(starting: style.top, ending: style.bottom)!.draw(in: band, angle: 270)
    let attributes: [NSAttributedString.Key: Any] = [
        .font: NSFont.systemFont(ofSize: 118, weight: .heavy),
        .foregroundColor: NSColor.white,
        .kern: 6,
    ]
    let text = NSAttributedString(string: style.label, attributes: attributes)
    let size = text.size()
    text.draw(at: NSPoint(x: band.midX - size.width / 2, y: band.midY - size.height / 2))
}

func png(_ style: Style, pixels: Int) -> Data {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: pixels, pixelsHigh: pixels, bitsPerSample: 8,
                               samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                               bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    NSGraphicsContext.current?.imageInterpolation = .high
    let t = NSAffineTransform()
    t.scale(by: CGFloat(pixels) / 1024)
    t.concat()
    draw(style)
    NSGraphicsContext.restoreGraphicsState()
    return rep.representation(using: .png, properties: [:])!
}

guard CommandLine.arguments.count == 2 else {
    FileHandle.standardError.write("usage: make_file_icons <out dir>\n".data(using: .utf8)!)
    exit(1)
}
let out = CommandLine.arguments[1]
let fm = FileManager.default
for (name, style) in styles {
    let set = "\(out)/\(name).iconset"
    try? fm.removeItem(atPath: set)
    try! fm.createDirectory(atPath: set, withIntermediateDirectories: true)
    for base in [16, 32, 128, 256, 512] {
        try! png(style, pixels: base).write(to: URL(fileURLWithPath: "\(set)/icon_\(base)x\(base).png"))
        try! png(style, pixels: base * 2).write(to: URL(fileURLWithPath: "\(set)/icon_\(base)x\(base)@2x.png"))
    }
    try! png(style, pixels: 256).write(to: URL(fileURLWithPath: "\(out)/\(name).png"))
}
print("ok")
