import Foundation

struct Row {
    let kind: String
    let count: Int
    let data: Data
}

let clips = ["idle", "walk", "run", "jump", "jump-running"]
let groups = ["ankle", "cuff", "hand", "head", "neck", "service-arm", "shoe", "sole", "torso", "trousers"]
let fits = ["jacket", "suit", "coverall", "bomber"].flatMap { style in
    ["regular", "relaxed", "oversize"].map { "\(style)-\($0)" }
}

func fail(_ message: String) -> Never {
    fputs("character-validate: \(message)\n", stderr)
    exit(1)
}

func u32(_ data: Data, _ offset: Int) -> UInt32 {
    UInt32(data[offset]) | UInt32(data[offset + 1]) << 8 |
        UInt32(data[offset + 2]) << 16 | UInt32(data[offset + 3]) << 24
}

func appendU32(_ value: UInt32, to data: inout Data) {
    data.append(UInt8(truncatingIfNeeded: value))
    data.append(UInt8(truncatingIfNeeded: value >> 8))
    data.append(UInt8(truncatingIfNeeded: value >> 16))
    data.append(UInt8(truncatingIfNeeded: value >> 24))
}

func appendI32(_ value: Int32, to data: inout Data) {
    appendU32(UInt32(bitPattern: value), to: &data)
}

func appendF32(_ value: Float, to data: inout Data) {
    appendU32(value.bitPattern, to: &data)
}

func appendF64(_ value: Double, to data: inout Data) {
    let bits = value.bitPattern
    for shift in stride(from: 0, to: 64, by: 8) { data.append(UInt8(truncatingIfNeeded: bits >> shift)) }
}

func text(_ data: Data) -> String? {
    String(data: data.prefix { $0 != 0 }, encoding: .utf8)
}

func loadStore(_ path: String) -> [String: Row] {
    let data: Data
    do { data = try Data(contentsOf: URL(fileURLWithPath: path)) }
    catch { fail("\(path): cannot read body file: \(error)") }
    let signature = Data([0x73, 0x63, 0x65, 0x6e, 0x65, 0x72, 0x20, 0x62, 0x6f, 0x64, 0x79, 0x20, 0x31, 0, 0, 0])
    guard data.count >= 16, data.prefix(16) == signature else { fail("\(path): wrong body-file signature") }
    let widths = ["u1": 1, "i4": 4, "f4": 4, "f8": 8]
    var rows: [String: Row] = [:]
    var offset = 16
    while offset < data.count {
        guard data.count - offset >= 48 else { fail("\(path): truncated array header") }
        let nameData = data.subdata(in: offset..<(offset + 40))
        let kindData = data.subdata(in: (offset + 40)..<(offset + 44))
        guard let name = text(nameData), !name.isEmpty, let kind = text(kindData),
              let width = widths[kind] else { fail("\(path): invalid array header") }
        let count = Int(u32(data, offset + 44))
        guard count <= (data.count - offset - 48) / width else { fail("\(path): array \(name) extends past end of file") }
        let size = count * width
        let start = offset + 48
        guard rows[name] == nil else { fail("\(path): duplicate array \(name)") }
        rows[name] = Row(kind: kind, count: count, data: data.subdata(in: start..<(start + size)))
        let padded = (size + 7) & ~7
        guard padded <= data.count - start else { fail("\(path): truncated array padding") }
        offset = start + padded
    }
    guard offset == data.count else { fail("\(path): trailing partial array") }
    return rows
}

func ints(_ row: Row, _ name: String) -> [Int32] {
    guard row.kind == "i4" else { fail("\(name): expected i4 array, got \(row.kind)") }
    return (0..<row.count).map { Int32(bitPattern: u32(row.data, $0 * 4)) }
}

func doubles(_ row: Row) -> [Double] {
    (0..<row.count).map { index in
        let start = index * 8
        var bits: UInt64 = 0
        for byte in 0..<8 { bits |= UInt64(row.data[start + byte]) << (byte * 8) }
        return Double(bitPattern: bits)
    }
}

func validateBase(_ path: String) {
    let arrays = loadStore(path)
    var required: Set<String> = ["rig.names", "rig.parents", "rig.bind", "mesh.chart", "mesh.shade", "mesh.crease"]
    for clip in clips {
        required.insert("rig.take.\(clip)")
        required.insert("rig.fps.\(clip)")
        required.insert("rig.loop.\(clip)")
        required.insert("rig.includesLoopEnd.\(clip)")
    }
    for group in groups { required.insert("faces.\(group)") }
    for profile in ["suit-blue", "blazer"] {
        for size in [256, 512] { required.insert("hand.\(profile).\(size)") }
        required.insert("head.panel.\(profile)")
    }
    for fit in fits {
        for field in ["starts", "joint", "weight", "point", "normal", "uv"] { required.insert("\(fit).\(field)") }
    }
    let missing = required.subtracting(arrays.keys)
    guard missing.isEmpty else { fail("missing base arrays: \(missing.sorted().joined(separator: ", "))") }

    let parentRow = arrays["rig.parents"]!
    let jointCount = parentRow.data.count / 4
    guard parentRow.kind == "i4", (1...256).contains(jointCount) else { fail("invalid rig parent array") }
    for clip in clips {
        let fps = arrays["rig.fps.\(clip)"]!
        guard fps.kind == "f8", fps.count == 1, (1...240).contains(doubles(fps)[0]) else { fail("\(clip): invalid frame rate") }
        let take = arrays["rig.take.\(clip)"]!
        guard take.kind == "f8", take.count > 0, take.count % (jointCount * 16) == 0 else { fail("\(clip): invalid joint take shape") }
        for suffix in ["loop", "includesLoopEnd"] {
            let flag = arrays["rig.\(suffix).\(clip)"]!
            guard flag.kind == "i4", flag.count == 1, [0, 1].contains(ints(flag, "\(clip) \(suffix)")[0]) else { fail("\(clip): invalid \(suffix) flag") }
        }
    }
    let vertices = arrays["mesh.shade"]!.count
    let chart = arrays["mesh.chart"]!
    guard chart.kind == "f8", chart.count == vertices * 2, doubles(chart).allSatisfy({ $0.isFinite }) else { fail("invalid mesh chart") }
    let indexed: Set<String> = ["head.faces", "head.front", "head.seam", "head.chin", "head.forehead", "head.ear"]
    for (name, row) in arrays where name.hasPrefix("faces.") || name.hasPrefix("section.") || name.hasPrefix("anchor.") || name.hasPrefix("head.pin.") || indexed.contains(name) {
        if row.kind == "i4", ints(row, name).contains(where: { $0 < 0 || $0 >= vertices }) { fail("\(name): index outside mesh") }
    }
    for fit in fits {
        let starts = ints(arrays["\(fit).starts"]!, "\(fit).starts")
        let joints = ints(arrays["\(fit).joint"]!, "\(fit).joint")
        let weight = arrays["\(fit).weight"]!
        guard weight.kind == "f4" else { fail("\(fit): weights must be f4") }
        let weights = (0..<weight.count).map { index -> Float in
            let bits = u32(weight.data, index * 4)
            return Float(bitPattern: bits)
        }
        guard starts.count == vertices + 1, starts.first == 0, starts.last == Int32(weights.count),
              weights.count == joints.count else { fail("\(fit): invalid influence table offsets") }
        for vertex in 0..<vertices {
            let begin = Int(starts[vertex]), end = Int(starts[vertex + 1])
            guard begin >= 0, end >= begin, end <= weights.count, (1...4).contains(end - begin) else { fail("\(fit): vertex \(vertex) has invalid influence count") }
            guard joints[begin..<end].allSatisfy({ $0 >= 0 && $0 < jointCount }) else { fail("\(fit): vertex \(vertex) references an invalid joint") }
            let sum = weights[begin..<end].reduce(0.0) { $0 + Double($1) }
            guard abs(sum - 1) <= 2e-6 else { fail("\(fit): vertex \(vertex) weights are not normalized") }
        }
    }
    print("\(arrays.count) arrays structurally valid")
}

func propertyList(_ path: String) -> [String: Any] {
    let data: Data
    do { data = try Data(contentsOf: URL(fileURLWithPath: path)) }
    catch { fail("\(path): cannot read property list: \(error)") }
    do {
        guard let object = try PropertyListSerialization.propertyList(from: data, options: [], format: nil) as? [String: Any] else { fail("\(path): expected a property-list dictionary") }
        return object
    } catch { fail("\(path): invalid property list: \(error)") }
}

func matrixBytes(_ data: Data, joints: Int, label: String) -> Data {
    let stride = joints * 128
    guard stride > 0, !data.isEmpty, data.count % stride == 0 else { fail("source has an incomplete joint frame in \(label)") }
    var result = Data(capacity: data.count)
    for frame in 0..<(data.count / stride) {
        for joint in 0..<joints {
            let base = frame * stride + joint * 128
            for row in 0..<4 {
                for column in 0..<4 {
                    let at = base + (column * 4 + row) * 8
                    result.append(contentsOf: data[at..<(at + 8)])
                }
            }
        }
    }
    return result
}

func compareRig(_ bodyPath: String, _ posesPath: String) {
    let source = propertyList(posesPath)
    guard let names = source["names"] as? [String], let parents = source["parents"] as? [NSNumber],
          let bind = source["bindWorld"] as? Data, let sourceClips = source["clips"] as? [String: [String: Any]] else { fail("poses plist is missing rig fields") }
    var expected: [String: Row] = [:]
    let nameData = Data(names.joined(separator: "\n").utf8)
    expected["rig.names"] = Row(kind: "u1", count: nameData.count, data: nameData)
    var parentData = Data()
    for value in parents { appendI32(value.int32Value, to: &parentData) }
    expected["rig.parents"] = Row(kind: "i4", count: parents.count, data: parentData)
    expected["rig.bind"] = Row(kind: "f8", count: bind.count / 8, data: matrixBytes(bind, joints: names.count, label: "bindWorld"))
    guard Set(sourceClips.keys) == Set(clips) else { fail("source clip names do not match the rig order") }
    var frameCounts: [String: Int] = [:]
    for clipName in clips {
        guard let clip = sourceClips[clipName], let frames = clip["frames"] as? [Data], let fps = clip["fps"] as? NSNumber,
              let loop = clip["loop"] as? NSNumber else { fail("\(clipName): source clip is missing fields") }
        let take = frames.reduce(into: Data()) { $0.append($1) }
        expected["rig.take.\(clipName)"] = Row(kind: "f8", count: take.count / 8, data: matrixBytes(take, joints: names.count, label: clipName))
        var fpsData = Data(); appendF64(fps.doubleValue, to: &fpsData)
        expected["rig.fps.\(clipName)"] = Row(kind: "f8", count: 1, data: fpsData)
        var loopData = Data(); appendI32(loop.boolValue ? 1 : 0, to: &loopData)
        expected["rig.loop.\(clipName)"] = Row(kind: "i4", count: 1, data: loopData)
        let includes = (clip["includesLoopEnd"] as? NSNumber)?.boolValue ?? false
        var includesData = Data(); appendI32(includes ? 1 : 0, to: &includesData)
        expected["rig.includesLoopEnd.\(clipName)"] = Row(kind: "i4", count: 1, data: includesData)
        frameCounts[clipName] = frames.count
    }
    let actual = loadStore(bodyPath)
    for (name, row) in expected {
        guard let found = actual[name], found.kind == row.kind, found.count == row.count, found.data == row.data else {
            fail("\(name): native array differs from the Harbor District plist")
        }
    }
    let unexpected = Set(actual.keys).subtracting(expected.keys).filter { !$0.hasPrefix("hand.") }.sorted()
    guard unexpected.isEmpty else { fail("unexpected native arrays: \(unexpected.joined(separator: ", "))") }
    print("\(expected.count) arrays byte-match the Harbor District source; " + clips.map { "\($0) \(frameCounts[$0] ?? 0) frames" }.joined(separator: ", "))
}

switch CommandLine.arguments.dropFirst().first ?? "" {
case "base" where CommandLine.arguments.count == 3:
    validateBase(CommandLine.arguments[2])
case "rig" where CommandLine.arguments.count == 4:
    compareRig(CommandLine.arguments[2], CommandLine.arguments[3])
default:
    fail("usage: character_validate (base BASE.bin | rig RIG.bin poses.plist)")
}
