"""Serialize small split UE4 packages and read independent reference Ogg pages for the DE audio test."""
from pathlib import Path
import struct

TAG = 0x9e2a83c1
GENERIC = "SFX/FEET/GENERIC/S_000"
GRASS = "SFX/FEET/GRASS/S_000"
POLICE = "Streams/New/AA/DJ_AA_GN_001"
FEET = "SFX/FEET/Pak_FEET"
BANK = "SFX/FEET/Bank_GENERIC"


def integers(*values):
    return struct.pack("<" + "I" * len(values), *(v & 0xffffffff for v in values))


def package(root, path, cls, fields, export):
    owner = "/Script/Engine" if cls == "SoundWave" else "/Script/GTABase"
    package_exports(root, path, [(owner, cls, Path(path).name, 0, 0, lambda name: export(name)[:-4])], fields)


def package_exports(root, path, exports, fields):
    modules = list(dict.fromkeys(row[0] for row in exports))
    names = list(dict.fromkeys(["None", "/Script/CoreUObject", "Class", "Package", *modules,
                                *(row[1] for row in exports), *(row[2] for row in exports), *fields]))

    def name(text, instance=0):
        return integers(names.index(text), instance)

    contents = [row[-1](name) for row in exports]
    table = bytearray()
    for item in names:
        text = item.encode() + b"\0"
        table += integers(len(text)) + text + integers(0)
    imports = b"".join(name("/Script/CoreUObject") + name("Class") + integers(~(len(exports) + modules.index(row[0]))) + name(row[1]) for row in exports)
    imports += b"".join(name("/Script/CoreUObject") + name("Package") + integers(0) + name(mod) for mod in modules)
    header = bytearray(193)
    header[:32] = integers(TAG, -7, 0, 0, 0, 0, 0, 5)
    header[32:37] = b"None\0"
    imp = len(header) + len(table)
    exp = imp + len(imports)
    total = exp + len(exports) * 104 + 4
    struct.pack_into("<I", header, 24, total)
    struct.pack_into("<IIIIIIIII", header, 37, 0x80000000, len(names), len(header), 0, 0, len(exports), exp, len(exports) + len(modules), imp)
    struct.pack_into("<I", header, 73, total - 4)
    rows = bytearray()
    offset = total
    for i, (_, _, obj, instance, outer, _) in enumerate(exports):
        row = bytearray(104)
        row[:28] = integers(~i, 0, 0, outer) + name(obj, instance) + integers(8 if outer else 11)
        struct.pack_into("<QQ", row, 28, len(contents[i]), offset)
        rows += row
        offset += len(contents[i])
    out = root / path
    out.parent.mkdir(parents=True, exist_ok=True)
    out.with_suffix(".uasset").write_bytes(header + table + imports + rows + integers(0))
    out.with_suffix(".uexp").write_bytes(b"".join(contents) + integers(TAG))


def references(root, path, cls, field, refs):
    names = [f"/Game/SanAndreas/Audio/{ref}.{Path(ref).name}" if ref else "None" for ref in refs]

    def export(name):
        values = integers(len(refs)) + b"".join(name(value) + integers(0) for value in names)
        return (name(field) + name("ArrayProperty") + integers(len(values), 0) + name("SoftObjectProperty") + b"\0" +
                values + name("None") + integers(0, TAG))

    package(root, path, cls, [field, "ArrayProperty", "SoftObjectProperty", *names], export)


def synthetic_ogg(seed):
    # Test-owned 50 ms tones generated with FFmpeg's lavfi sine source and libvorbis.
    # Mono uses 440 Hz at 16000 Hz and stereo uses 660 Hz at 48000 Hz:
    # ffmpeg -f lavfi -i sine=frequency=F:sample_rate=R:duration=0.05 -ar R -ac C
    #        -c:a libvorbis -q:a 0 -map_metadata -1 -fflags +bitexact -flags:a +bitexact output.ogg
    layout = "stereo" if seed == 3 else "mono"
    src = Path(__file__).with_name("fixtures") / f"de-cooked-tone-{layout}.ogg"
    data = bytearray(src.read_bytes())
    # Give each bank a distinct payload while keeping the acoustic sample intact.
    pos = 0
    while pos < len(data):
        assert data[pos:pos + 4] == b"OggS"
        segments = data[pos + 26]
        table_end = pos + 27 + segments
        end = table_end + sum(data[pos + 27:table_end])
        struct.pack_into("<I", data, pos + 14, seed)
        struct.pack_into("<I", data, pos + 22, 0)
        crc = 0
        for byte in data[pos:end]:
            crc ^= byte << 24
            for _ in range(8):
                crc = ((crc << 1) ^ (0x04c11db7 if crc & 0x80000000 else 0)) & 0xffffffff
        struct.pack_into("<I", data, pos + 22, crc)
        pos = end
    return bytes(data)


def wave(root, path, data, cls="SoundWave"):
    def export(name):
        return (name("None") + integers(0, 1, 1) + name("OGG20000-1-1-1-1-1") + integers(0x48, len(data), len(data), 0, 0) +
                data + bytes(16) + integers(TAG))

    package(root, path, cls, ["SoundWave", "OGG20000-1-1-1-1-1"], export)


def streamed_wave(root, path, data, seek=True, damage=None):
    # Split inside an Ogg page and pad both chunks on disk. A successful
    # comparison with data requires interpreting each chunk's AudioDataSize.
    split = len(data) // 2
    pieces = (data[:split], data[split:])
    bulk = bytearray()
    chunks = bytearray()
    for index, piece in enumerate(pieces):
        stored = piece + bytes([0xcd]) * (9 + index)
        offset = len(bulk)
        if index == 1 and damage == "overlapping-chunks":
            offset -= 1
        flags = 0x10503 if damage == "compressed-bulk-flag" else 0x10501
        size = len(stored)
        audio_size = size + 1 if damage == "oversized-audio" else len(piece)
        chunks += struct.pack("<IIIIQII", 1, flags, size, size, offset, size, audio_size)
        bulk += stored

    def export(name):
        props = name("bStreaming") + name("BoolProperty") + integers(0, 0) + b"\x01\0" + name("None")
        tail = integers(0, 1) + bytes(16) + integers(len(pieces)) + name("OPUS" if damage == "stream-format" else "OGG")
        if seek:
            prefix = bytearray(data[:128])
            if damage == "wrong-stream-prefix":
                prefix[-1] ^= 0x04
            tail_seek = integers(1, 1) + struct.pack("<fQ", 0.0, len(data) + 1 if damage == "seek-past-end" else 0)
            tail_seek += integers(0, len(prefix)) + prefix
        else:
            tail_seek = b""
        return props + tail + chunks + tail_seek + integers(TAG)

    package(root, path, "SoundWave", ["bStreaming", "BoolProperty", "OGG", "OPUS"], export)
    if damage == "short-bulk":
        bulk.pop()
    (root / path).with_suffix(".ubulk").write_bytes(bulk)


def create_synthetic(root, expected):
    expected.mkdir()
    second = "SFX/FEET/Bank_GRASS"
    references(root, FEET, "GTASoundPak", "Banks", [BANK, second])
    references(root, BANK, "GTASoundBank", "Sounds", [GENERIC])
    references(root, second, "GTASoundBank", "Sounds", [GRASS])
    references(root, "Streams/Bank_AA", "GTASoundBank", "Sounds", [POLICE])
    for index, path in enumerate((GENERIC, GRASS, POLICE)):
        data = synthetic_ogg(index + 1)
        if path == GENERIC:
            wave(root, path, data)
        else:
            streamed_wave(root, path, data, seek=(path == POLICE))
        (expected / f"{index}.ogg").write_bytes(data)


def damaged_roots(work):
    for case in ("missing-export", "short-names", "truncated-sound", "malformed-page", "flipped-audio", "wrong-size", "wrong-class", "null-entry"):
        root = work / case
        references(root, FEET, "GTASoundPak", "Banks", [BANK])
        references(root, BANK, "GTASoundBank", "Sounds", [None, GENERIC] if case == "null-entry" else [GENERIC])
        wave(root, GENERIC, synthetic_ogg(3), "Texture2D" if case == "wrong-class" else "SoundWave")
        asset, exp = (root / GENERIC).with_suffix(".uasset"), (root / GENERIC).with_suffix(".uexp")
        if case == "missing-export":
            exp.unlink()
        elif case == "short-names":
            asset.write_bytes(asset.read_bytes()[:43])
        elif case == "truncated-sound":
            exp.write_bytes(exp.read_bytes()[:-21])
        elif case == "malformed-page":
            data = bytearray(exp.read_bytes())
            data[data.rindex(b"OggS") + 5] &= ~4
            exp.write_bytes(data)
        elif case == "flipped-audio":
            data = bytearray(exp.read_bytes())
            # Last encoded packet, just before the GUID and the package end tag.
            data[-21] ^= 0x08
            exp.write_bytes(data)
        elif case == "wrong-size":
            data = bytearray(exp.read_bytes())
            struct.pack_into("<I", data, data.index(b"OggS") - 12, 37)
            exp.write_bytes(data)
        yield case, root
    for case in ("short-bulk", "overlapping-chunks", "compressed-bulk-flag", "oversized-audio", "stream-format", "wrong-stream-prefix", "seek-past-end"):
        root = work / case
        references(root, FEET, "GTASoundPak", "Banks", [BANK])
        references(root, BANK, "GTASoundBank", "Sounds", [GENERIC])
        streamed_wave(root, GENERIC, synthetic_ogg(3), damage=case)
        yield case, root
