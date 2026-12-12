// [INPUT]: 本地动作配置和 macOS 已安装 App 的图标。
// [OUTPUT]: 板上 App 列表及 LVGL 可直接绘制的图标。
// [POS]: 构建前离线执行，在固件中保留可复现的生成结果。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
import AppKit

struct Action: Decodable {
    let kind: String
    let bundle_id: String?
    let label: String?
    let icon_resource: String?
}

struct ExportError: LocalizedError {
    let message: String
    var errorDescription: String? { message }
}

let iconSize = 56
let bytesPerRow = iconSize * 4

func iconPixels(for bundleID: String, resource: String?) throws -> [UInt8] {
    guard let url = NSWorkspace.shared.urlForApplication(withBundleIdentifier: bundleID) else {
        throw ExportError(message: "Mac 上找不到应用 \(bundleID)")
    }
    let icon: NSImage
    if let resource {
        guard resource.range(of: #"^[A-Za-z0-9_-]+\.(png|icns)$"#, options: .regularExpression) != nil,
              let root = Bundle(url: url)?.resourceURL,
              let image = NSImage(contentsOf: root.appendingPathComponent(resource)) else {
            throw ExportError(message: "无法读取 \(bundleID) 的图标资源 \(resource)")
        }
        icon = image
    } else {
        icon = NSWorkspace.shared.icon(forFile: url.path)
    }
    var pixels = [UInt8](repeating: 0, count: bytesPerRow * iconSize)
    try pixels.withUnsafeMutableBytes { buffer in
        let layout = CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.premultipliedFirst.rawValue
        guard let colorSpace = CGColorSpace(name: CGColorSpace.sRGB),
              let context = CGContext(data: buffer.baseAddress, width: iconSize, height: iconSize,
                                      bitsPerComponent: 8, bytesPerRow: bytesPerRow,
                                      space: colorSpace,
                                      bitmapInfo: layout) else {
            throw ExportError(message: "无法为 \(bundleID) 创建图标位图")
        }
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = NSGraphicsContext(cgContext: context, flipped: false)
        NSGraphicsContext.current?.imageInterpolation = .high
        icon.draw(in: NSRect(x: 0, y: 0, width: iconSize, height: iconSize))
        NSGraphicsContext.restoreGraphicsState()
    }
    for offset in stride(from: 0, to: pixels.count, by: 4) {
        let alpha = Int(pixels[offset + 3])
        guard alpha > 0 && alpha < 255 else { continue }
        for channel in offset..<(offset + 3) {
            pixels[channel] = UInt8(min(255, (Int(pixels[channel]) * 255 + alpha / 2) / alpha))
        }
    }
    return pixels
}

func cString(_ value: String) -> String {
    "\"" + value.replacingOccurrences(of: "\\", with: "\\\\")
        .replacingOccurrences(of: "\"", with: "\\\"") + "\""
}

func generate(from config: URL) throws -> String {
    let actions = try JSONDecoder().decode([String: Action].self, from: Data(contentsOf: config))
    let apps = actions.filter { $0.value.kind == "app" }.sorted {
        $0.key.compare($1.key, options: .numeric) == .orderedAscending
    }
    guard !apps.isEmpty else { throw ExportError(message: "配置中至少需要一个 App") }
    var source = """
    // [INPUT]: export_app_icons.swift 读取的 macOS 图标与动作配置。
    // [OUTPUT]: App 图标描述符和 k_actions。
    // [POS]: 由 dusk_mac_page.c 编译进设备固件。
    // [PROTOCOL]: Update this header on change, then check AGENTS.md
    // 由脚本生成，请修改动作配置后重新导出。


    """
    var rows = [String]()
    for (key, action) in apps {
        guard let id = Int(key), (1...99).contains(id), String(id) == key,
              let bundleID = action.bundle_id, let label = action.label,
              !label.trimmingCharacters(in: .whitespaces).isEmpty,
              label.rangeOfCharacter(from: .controlCharacters.union(.newlines)) == nil else {
            throw ExportError(message: "动作 \(key) 缺少有效的编号、应用标识或显示名称")
        }
        let pixels = try iconPixels(for: bundleID, resource: action.icon_resource)
        source += "static const LV_ATTRIBUTE_MEM_ALIGN uint8_t s_mac_icon_\(id)_data[] =\n"
        for offset in stride(from: 0, to: pixels.count, by: 192) {
            let row = pixels[offset..<min(offset + 192, pixels.count)]
            source += "    \"" + row.map { String(format: "\\x%02x", $0) }.joined() + "\"\n"
        }
        source += """
            ;
        static const lv_image_dsc_t s_mac_icon_\(id) = {
            .header = {
                .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_ARGB8888,
                .w = \(iconSize), .h = \(iconSize), .stride = \(bytesPerRow),
            },
            .data_size = sizeof(s_mac_icon_\(id)_data) - 1,
            .data = s_mac_icon_\(id)_data,
        };


        """
        let space = label.utf8.first.map { $0 < 128 } == true ? " " : ""
        rows.append("    {\(id), \(cString(label)), \(cString("已打开" + space + label)), &s_mac_icon_\(id)},")
    }
    return source + "static const mac_action_t k_actions[] = {\n" + rows.joined(separator: "\n") + "\n};\n"
}

do {
    guard CommandLine.arguments.count == 3 else {
        throw ExportError(message: "用法：swift export_app_icons.swift <actions.json> <dusk_mac_apps.inc>")
    }
    let contents = try generate(from: URL(fileURLWithPath: CommandLine.arguments[1]))
    try contents.write(toFile: CommandLine.arguments[2], atomically: true, encoding: .utf8)
} catch {
    FileHandle.standardError.write(Data((error.localizedDescription + "\n").utf8))
    exit(EXIT_FAILURE)
}
