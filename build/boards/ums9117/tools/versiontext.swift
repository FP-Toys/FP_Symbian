// FP_Symbian (2026). Licensed under the Eclipse Public License v1.0 (EPL-1.0); see LICENSE.
// versiontext.swift -- draws one line of text, centred, in gray on white, into a W x H RGB bitmap, and writes the
// raw bytes (W*H*3, row order) to stdout. Used by setversion.py for the version line of the splash: macOS has no
// Segoe UI (mksplash.ps1's font), so the line is drawn with Helvetica Neue at the same size and colour.
//   swift versiontext.swift "Ver 0.0.2" 240 20 > text.rgb
import AppKit

let args = CommandLine.arguments
let text = args[1], w = Int(args[2])!, h = Int(args[3])!
// 32 bits per pixel: AppKit cannot draw into a 24-bit bitmap (no graphics context for it)
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: w, pixelsHigh: h, bitsPerSample: 8, samplesPerPixel: 4,
                           hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: w * 4,
                           bitsPerPixel: 32)!
NSGraphicsContext.saveGraphicsState()
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
NSColor.white.setFill()
NSRect(x: 0, y: 0, width: w, height: h).fill()
let font = NSFont(name: "HelveticaNeue", size: 12) ?? NSFont.systemFont(ofSize: 12)
let gray = NSColor(deviceRed: 90 / 255.0, green: 90 / 255.0, blue: 90 / 255.0, alpha: 1)
let s = NSAttributedString(string: text, attributes: [.font: font, .foregroundColor: gray])
let size = s.size()
s.draw(at: NSPoint(x: (CGFloat(w) - size.width) / 2, y: (CGFloat(h) - size.height) / 2))
NSGraphicsContext.restoreGraphicsState()
let p = rep.bitmapData!
var out = Data(capacity: w * h * 3)
for i in 0..<(w * h) { out.append(contentsOf: [p[i * 4], p[i * 4 + 1], p[i * 4 + 2]]) }
FileHandle.standardOutput.write(out)
