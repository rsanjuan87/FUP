// Draws previews of the engraved "Apps de FUP" folder icon as it would look on Windows (Explorer)
// and Linux (GNOME Files). Neither writer has a folder to icon yet; this only shows the design.
//
// Usage: swiftc -O tools/make_folder_previews.swift -o /tmp/fup_previews
//        /tmp/fup_previews app/imgs/folder_glyph.png app/imgs/folder_glyph_phone.png dist/previews
import AppKit

func layer(_ size: NSSize, _ draw: () -> Void) -> NSImage {
    let image = NSImage(size: size)
    image.lockFocus()
    draw()
    image.unlockFocus()
    return image
}

func tinted(_ shape: NSImage, _ color: NSColor, _ size: NSSize) -> NSImage {
    layer(size) {
        shape.draw(in: NSRect(origin: .zero, size: size))
        color.set()
        NSRect(origin: .zero, size: size).fill(using: .sourceIn)
    }
}

struct Palette {
    var tabTop: NSColor, tabBottom: NSColor
    var faceTop: NSColor, faceBottom: NSColor
    var edge: NSColor            // thin darker outline of the face
    var deepBody: NSColor, deepShadow: NSColor
    var shallowBody: NSColor, shallowShadow: NSColor
}

let windows = Palette(
    tabTop: NSColor(srgbRed: 0.90, green: 0.66, blue: 0.20, alpha: 1),
    tabBottom: NSColor(srgbRed: 0.83, green: 0.56, blue: 0.10, alpha: 1),
    faceTop: NSColor(srgbRed: 1.00, green: 0.84, blue: 0.45, alpha: 1),
    faceBottom: NSColor(srgbRed: 0.97, green: 0.72, blue: 0.26, alpha: 1),
    edge: NSColor(srgbRed: 0.80, green: 0.54, blue: 0.08, alpha: 0.55),
    deepBody: NSColor(srgbRed: 0.50, green: 0.30, blue: 0.02, alpha: 0.46),
    deepShadow: NSColor(srgbRed: 0.36, green: 0.20, blue: 0.0, alpha: 0.75),
    shallowBody: NSColor(srgbRed: 0.50, green: 0.30, blue: 0.02, alpha: 0.16),
    shallowShadow: NSColor(srgbRed: 0.36, green: 0.20, blue: 0.0, alpha: 0.45))

let linux = Palette(
    tabTop: NSColor(srgbRed: 0.33, green: 0.62, blue: 0.93, alpha: 1),
    tabBottom: NSColor(srgbRed: 0.21, green: 0.52, blue: 0.89, alpha: 1),
    faceTop: NSColor(srgbRed: 0.62, green: 0.78, blue: 0.96, alpha: 1),
    faceBottom: NSColor(srgbRed: 0.45, green: 0.68, blue: 0.93, alpha: 1),
    edge: NSColor(srgbRed: 0.16, green: 0.40, blue: 0.75, alpha: 0.5),
    deepBody: NSColor(srgbRed: 0.10, green: 0.30, blue: 0.50, alpha: 0.50),
    deepShadow: NSColor(srgbRed: 0.04, green: 0.18, blue: 0.34, alpha: 0.75),
    shallowBody: NSColor(srgbRed: 0.10, green: 0.30, blue: 0.50, alpha: 0.16),
    shallowShadow: NSColor(srgbRed: 0.04, green: 0.18, blue: 0.34, alpha: 0.45))

/// Flat folder (back panel with tab + front face) on a 512 x 512 canvas.
func drawFolder(_ p: Palette, radius: CGFloat) {
    let back = NSBezierPath()
    back.move(to: NSPoint(x: 40, y: 110))
    back.line(to: NSPoint(x: 40, y: 410))
    back.appendArc(withCenter: NSPoint(x: 40 + radius, y: 410 - radius + 0), radius: radius,
                   startAngle: 180, endAngle: 90, clockwise: true)
    back.line(to: NSPoint(x: 190, y: 410 + 0))
    back.curve(to: NSPoint(x: 220, y: 392), controlPoint1: NSPoint(x: 206, y: 410), controlPoint2: NSPoint(x: 208, y: 392))
    back.line(to: NSPoint(x: 472 - radius, y: 392))
    back.appendArc(withCenter: NSPoint(x: 472 - radius, y: 392 - radius), radius: radius,
                   startAngle: 90, endAngle: 0, clockwise: true)
    back.line(to: NSPoint(x: 472, y: 110))
    back.close()
    NSGradient(starting: p.tabTop, ending: p.tabBottom)!.draw(in: back, angle: 270)

    let face = NSBezierPath(roundedRect: NSRect(x: 40, y: 64, width: 432, height: 296), xRadius: radius, yRadius: radius)
    NSGradient(starting: p.faceTop, ending: p.faceBottom)!.draw(in: face, angle: 270)
    p.edge.setStroke()
    face.lineWidth = 1.5
    face.stroke()
}

/// Engraved glyph with the phone cut out of it, drawn inside `rect` (same recipe as mac_effects.mm).
func drawEngraved(glyph: NSImage, phone: NSImage, rect: NSRect, palette p: Palette) {
    let side = rect.width
    let gs = NSSize(width: side, height: side)
    let full = NSRect(origin: .zero, size: gs)
    let dy = side / 160
    let gap = side / 70

    func engrave(_ shape: NSImage, _ body: NSColor, _ shadow: NSColor, _ detail: NSImage?, _ detailFraction: CGFloat) {
        let light = tinted(shape, NSColor(white: 1, alpha: 0.9), gs)
        let rim = layer(gs) {
            light.draw(in: full.offsetBy(dx: 0, dy: -dy * 0.8), from: .zero, operation: .sourceOver, fraction: 1)
            shape.draw(in: full, from: .zero, operation: .destinationOut, fraction: 1)
        }
        let bodyImage = tinted(shape, body, gs)
        let inner = layer(gs) {
            shadow.set()
            full.insetBy(dx: 3, dy: 3).fill()
            shape.draw(in: full.offsetBy(dx: 0, dy: -dy), from: .zero, operation: .destinationOut, fraction: 1)
            shape.draw(in: full, from: .zero, operation: .destinationIn, fraction: 1)
        }
        rim.draw(in: rect, from: .zero, operation: .sourceOver, fraction: 1)
        bodyImage.draw(in: rect, from: .zero, operation: .sourceOver, fraction: 1)
        detail?.draw(in: rect, from: .zero, operation: .sourceOver, fraction: detailFraction)
        inner.draw(in: rect, from: .zero, operation: .sourceOver, fraction: 1)
    }

    let grown = layer(gs) {
        for i in 0..<16 {
            let a = CGFloat(i) * .pi / 8
            phone.draw(in: full.offsetBy(dx: cos(a) * gap, dy: sin(a) * gap), from: .zero, operation: .sourceOver, fraction: 1)
        }
    }
    let rest = layer(gs) {
        glyph.draw(in: full, from: .zero, operation: .sourceOver, fraction: 1)
        grown.draw(in: full, from: .zero, operation: .destinationOut, fraction: 1)
    }
    let phoneDetail = layer(gs) {
        glyph.draw(in: full, from: .zero, operation: .sourceOver, fraction: 1)
        phone.draw(in: full, from: .zero, operation: .destinationIn, fraction: 1)
    }
    engrave(rest, p.deepBody, p.deepShadow, glyph, 0.22)
    engrave(phone, p.shallowBody, p.shallowShadow, phoneDetail, 0.35)
}

func folderIcon(_ p: Palette, radius: CGFloat, glyph: NSImage?, phone: NSImage?, side: CGFloat, centerY: CGFloat) -> NSImage {
    layer(NSSize(width: 512, height: 512)) {
        drawFolder(p, radius: radius)
        if let glyph = glyph, let phone = phone {
            drawEngraved(glyph: glyph, phone: phone,
                         rect: NSRect(x: (512 - side) / 2, y: centerY - side / 2, width: side, height: side), palette: p)
        }
    }
}

// MARK: - Mockups

func text(_ s: String, at point: NSPoint, size: CGFloat, color: NSColor, weight: NSFont.Weight = .regular, centeredIn width: CGFloat? = nil) {
    let font = NSFont.systemFont(ofSize: size, weight: weight)
    let attrs: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: color]
    var origin = point
    if let width = width {
        origin.x += (width - (s as NSString).size(withAttributes: attrs).width) / 2
    }
    (s as NSString).draw(at: origin, withAttributes: attrs)
}

func roundedFill(_ rect: NSRect, _ radius: CGFloat, _ color: NSColor) {
    color.setFill()
    NSBezierPath(roundedRect: rect, xRadius: radius, yRadius: radius).fill()
}

func save(_ image: NSImage, _ path: String) {
    let rep = NSBitmapImageRep(data: image.tiffRepresentation!)!
    try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: path))
}

/// Windows 11 Explorer, large icons, light theme.
func windowsMockup(ours: NSImage, plain: NSImage) -> NSImage {
    let size = NSSize(width: 1100, height: 640)
    return layer(size) {
        NSColor(srgbRed: 0.80, green: 0.83, blue: 0.90, alpha: 1).setFill()
        NSRect(origin: .zero, size: size).fill()
        let win = NSRect(x: 40, y: 40, width: 1020, height: 560)
        roundedFill(win.offsetBy(dx: 0, dy: -6), 10, NSColor(white: 0, alpha: 0.12))
        roundedFill(win, 10, NSColor(srgbRed: 0.98, green: 0.98, blue: 0.99, alpha: 1))
        // title bar with the tab
        NSColor(srgbRed: 0.93, green: 0.94, blue: 0.96, alpha: 1).setFill()
        NSBezierPath(roundedRect: NSRect(x: win.minX, y: win.maxY - 46, width: win.width, height: 46), xRadius: 10, yRadius: 10).fill()
        NSRect(x: win.minX, y: win.maxY - 46, width: win.width, height: 12).fill()
        roundedFill(NSRect(x: win.minX + 14, y: win.maxY - 40, width: 190, height: 34), 7, NSColor.white)
        text("FUP", at: NSPoint(x: win.minX + 36, y: win.maxY - 31), size: 13, color: NSColor(white: 0.1, alpha: 1))
        text("—      ☐      ✕", at: NSPoint(x: win.maxX - 130, y: win.maxY - 31), size: 13, color: NSColor(white: 0.25, alpha: 1))
        // address bar
        roundedFill(NSRect(x: win.minX + 150, y: win.maxY - 90, width: 560, height: 30), 6, NSColor(white: 0.94, alpha: 1))
        text("Start menu  ›  Programs  ›  FUP", at: NSPoint(x: win.minX + 166, y: win.maxY - 83), size: 13, color: NSColor(white: 0.2, alpha: 1))
        NSColor(white: 0.88, alpha: 1).setFill()
        NSRect(x: win.minX, y: win.maxY - 100, width: win.width, height: 1).fill()
        // items
        let items: [(NSImage, String)] = [(ours, "Apps de FUP"), (plain, "Documents"), (plain, "Downloads")]
        for (i, item) in items.enumerated() {
            let x = win.minX + 60 + CGFloat(i) * 190
            if i == 0 { roundedFill(NSRect(x: x - 14, y: win.maxY - 330, width: 188, height: 206), 8, NSColor(srgbRed: 0.80, green: 0.89, blue: 0.99, alpha: 1)) }
            item.0.draw(in: NSRect(x: x, y: win.maxY - 300, width: 160, height: 160))
            text(item.1, at: NSPoint(x: x, y: win.maxY - 322), size: 14, color: NSColor(white: 0.1, alpha: 1), centeredIn: 160)
        }
        // small size row (list view icon size)
        text("Details view", at: NSPoint(x: win.minX + 60, y: win.minY + 130), size: 12, color: NSColor(white: 0.45, alpha: 1))
        for (i, s) in [16.0, 24.0, 32.0, 48.0].enumerated() {
            let x = win.minX + 60 + CGFloat(i) * 80
            ours.draw(in: NSRect(x: x, y: win.minY + 60, width: CGFloat(s), height: CGFloat(s)))
            text("\(Int(s)) px", at: NSPoint(x: x, y: win.minY + 36), size: 11, color: NSColor(white: 0.45, alpha: 1))
        }
    }
}

/// GNOME Files (Nautilus), Adwaita light.
func linuxMockup(ours: NSImage, plain: NSImage) -> NSImage {
    let size = NSSize(width: 1100, height: 640)
    return layer(size) {
        NSColor(srgbRed: 0.30, green: 0.22, blue: 0.40, alpha: 1).setFill()
        NSRect(origin: .zero, size: size).fill()
        let win = NSRect(x: 40, y: 40, width: 1020, height: 560)
        roundedFill(win.offsetBy(dx: 0, dy: -6), 12, NSColor(white: 0, alpha: 0.25))
        roundedFill(win, 12, NSColor(white: 0.98, alpha: 1))
        // header bar
        NSColor(srgbRed: 0.92, green: 0.92, blue: 0.92, alpha: 1).setFill()
        NSBezierPath(roundedRect: NSRect(x: win.minX, y: win.maxY - 48, width: win.width, height: 48), xRadius: 12, yRadius: 12).fill()
        NSRect(x: win.minX, y: win.maxY - 48, width: win.width, height: 14).fill()
        text("Home  ›  .local  ›  share  ›  applications", at: NSPoint(x: win.minX + 260, y: win.maxY - 31), size: 14, color: NSColor(white: 0.15, alpha: 1), weight: .semibold)
        // sidebar
        NSColor(srgbRed: 0.96, green: 0.96, blue: 0.96, alpha: 1).setFill()
        NSRect(x: win.minX, y: win.minY, width: 210, height: win.height - 48).fill()
        for (i, s) in ["Recent", "Starred", "Home", "Documents", "Downloads", "Pictures"].enumerated() {
            if i == 2 { roundedFill(NSRect(x: win.minX + 10, y: win.maxY - 118 - CGFloat(i) * 38, width: 190, height: 32), 8, NSColor(white: 0.85, alpha: 1)) }
            text(s, at: NSPoint(x: win.minX + 30, y: win.maxY - 110 - CGFloat(i) * 38), size: 14, color: NSColor(white: 0.15, alpha: 1))
        }
        // grid
        let items: [(NSImage, String)] = [(ours, "Apps de FUP"), (plain, "Documents"), (plain, "Downloads")]
        for (i, item) in items.enumerated() {
            let x = win.minX + 260 + CGFloat(i) * 200
            if i == 0 { roundedFill(NSRect(x: x - 14, y: win.maxY - 310, width: 188, height: 210), 10, NSColor(srgbRed: 0.84, green: 0.89, blue: 0.97, alpha: 1)) }
            item.0.draw(in: NSRect(x: x, y: win.maxY - 270, width: 160, height: 160))
            text(item.1, at: NSPoint(x: x, y: win.maxY - 298), size: 14, color: NSColor(white: 0.1, alpha: 1), centeredIn: 160)
        }
        text("List view", at: NSPoint(x: win.minX + 260, y: win.minY + 130), size: 12, color: NSColor(white: 0.45, alpha: 1))
        for (i, s) in [16.0, 24.0, 32.0, 48.0].enumerated() {
            let x = win.minX + 260 + CGFloat(i) * 80
            ours.draw(in: NSRect(x: x, y: win.minY + 60, width: CGFloat(s), height: CGFloat(s)))
            text("\(Int(s)) px", at: NSPoint(x: x, y: win.minY + 36), size: 11, color: NSColor(white: 0.45, alpha: 1))
        }
    }
}

// MARK: - Main

let args = CommandLine.arguments
guard args.count == 4, let glyph = NSImage(contentsOfFile: args[1]), let phone = NSImage(contentsOfFile: args[2]) else {
    FileHandle.standardError.write("usage: make_folder_previews <glyph.png> <phone.png> <out_dir>\n".data(using: .utf8)!)
    exit(1)
}
let out = args[3]
try? FileManager.default.createDirectory(atPath: out, withIntermediateDirectories: true)

let winIcon = folderIcon(windows, radius: 26, glyph: glyph, phone: phone, side: 266, centerY: 212)
let winPlain = folderIcon(windows, radius: 26, glyph: nil, phone: nil, side: 0, centerY: 0)
let linIcon = folderIcon(linux, radius: 34, glyph: glyph, phone: phone, side: 276, centerY: 212)
let linPlain = folderIcon(linux, radius: 34, glyph: nil, phone: nil, side: 0, centerY: 0)

save(winIcon, out + "/windows_folder_icon.png")
save(linIcon, out + "/linux_folder_icon.png")
save(windowsMockup(ours: winIcon, plain: winPlain), out + "/windows_explorer_preview.png")
save(linuxMockup(ours: linIcon, plain: linPlain), out + "/linux_files_preview.png")
print("ok")
