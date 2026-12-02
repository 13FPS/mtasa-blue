"""Read authored GTA DE soft-object arrays independently of the C++ audio container."""
from pathlib import Path, PurePosixPath
import struct

PACKS = "FEET GENRL PAIN_A SCRIPT SPC_EA SPC_FA SPC_GA SPC_NA SPC_PA".split()
STATIONS = "AA ADVERTS AMBIENCE BEATS CH CO CR CUTSCENE DS HC MH MR NJ RE RG TK".split()


def package_names(asset):
    header = asset.read_bytes()
    if header[:8] != bytes.fromhex("c1832a9ef9ffffff"):
        raise ValueError(f"{asset} is not a split DE package")
    folder_bytes = struct.unpack_from("<I", header, 28)[0]
    count, pos = struct.unpack_from("<II", header, 36 + folder_bytes)
    names = []
    for _ in range(count):
        size = struct.unpack_from("<i", header, pos)[0]
        if size <= 0 or pos + size + 8 > len(header):
            raise ValueError(f"{asset} contains an invalid name")
        names.append(header[pos + 4:pos + 3 + size].decode("utf-8"))
        pos += size + 8

    return names


def name_at(names, data, offset):
    index, instance = struct.unpack_from("<II", data, offset)
    return names[index] + (f"_{instance - 1}" if instance else "")


def properties(asset, names, export):
    name = lambda pos: name_at(names, export, pos)
    pos = 0
    while name(pos) != "None":
        prop, kind = name(pos), name(pos + 8)
        size, arr = struct.unpack_from("<II", export, pos + 16)
        pos += 24
        inner = None
        boolean = None
        if kind in ("ArrayProperty", "EnumProperty", "ByteProperty"):
            inner = name(pos)
            pos += 8
        elif kind == "BoolProperty":
            boolean = bool(export[pos])
            pos += 1
        elif kind == "StructProperty":
            pos += 24
        guid = export[pos]
        pos += 1 + (16 if guid else 0)
        end = pos + size
        if end > len(export):
            raise ValueError(f"{asset} contains a truncated field")
        yield prop, kind, inner, arr, boolean, pos, end
        pos = end
    yield "None", None, None, 0, None, pos, pos + 8


def read_references(asset, field):
    names = package_names(asset)
    export = asset.with_suffix(".uexp").read_bytes()
    for prop, kind, inner, arr, _, pos, end in properties(asset, names, export):
        if prop == field:
            if (kind, inner, arr) != ("ArrayProperty", "SoftObjectProperty", 0):
                raise ValueError(f"{asset} has an unexpected {field} property")
            number = struct.unpack_from("<I", export, pos)[0]
            if end - pos != 4 + 12 * number:
                raise ValueError(f"{asset} has an invalid {field} array length")
            paths = []
            for slot in range(number):
                offset = pos + 4 + slot * 12
                ref = name_at(names, export, offset)
                if ref == "None":
                    paths.append(None)
                    continue
                prefix = "/Game/SanAndreas/Audio/"
                package, separator, obj = ref.rpartition(".")
                if not separator or not package.startswith(prefix):
                    raise ValueError(f"{asset} has invalid sound reference {ref}")
                rel = PurePosixPath(package[len(prefix):])
                if rel.is_absolute() or ".." in rel.parts or rel.name != obj or struct.unpack_from("<I", export, offset + 8)[0] != 0:
                    raise ValueError(f"{asset} has an unsupported subobject reference {ref}")
                paths.append(str(rel))
            return paths
    raise ValueError(f"No {field} property in {asset}")


def write_original_ogg(root, sample, destination):
    asset = (root / sample).with_suffix(".uasset")
    names = package_names(asset)
    export = asset.with_suffix(".uexp").read_bytes()
    tail = 0
    streamed = False
    for field, _, _, _, value, _, tail in properties(asset, names, export):
        if field == "bStreaming":
            streamed = value
    if streamed:
        count = struct.unpack_from("<I", export, tail + 24)[0]
        if name_at(names, export, tail + 28) != "OGG" or not count:
            raise ValueError(f"{asset} lacks an Ogg chunk table")
        raw = bytearray()
        with asset.with_suffix(".ubulk").open("rb") as bulk:
            for i in range(count):
                _, _, _, _, offset, stored, audio = struct.unpack_from("<IIIIQII", export, tail + 36 + i * 32)
                if not 0 < audio <= stored:
                    raise ValueError(f"{asset} has an invalid streamed chunk")
                bulk.seek(offset)
                piece = bulk.read(audio)
                if len(piece) != audio:
                    raise ValueError(f"{asset} has a truncated streamed chunk")
                raw += piece
        first = 0
    else:
        raw = export
        first = raw.index(b"OggS", tail)
    pos = first
    while raw[pos:pos + 4] == b"OggS" and pos + 27 <= len(raw):
        eos = raw[pos + 5] & 4
        table = pos + 27 + raw[pos + 26]
        end = table + sum(raw[pos + 27:table])
        if end > len(raw):
            break
        pos = end
        if eos:
            destination.write_bytes(raw[first:end])
            return
    raise ValueError(f"{asset} lacks complete source Ogg pages")


def select_retail_cases(root, require_all, slot_plan=None):
    # Index the extracted pairs once. Enumerating all 63k authoring references
    # should not cause 63k filesystem probes on a partial installation.
    available = {str(f.relative_to(root).with_suffix("")).replace("\\", "/").casefold(): f for f in root.rglob("*.uasset")
                 if f.with_suffix(".uexp").is_file()}
    cases, groups = [], {}
    for group, group_name in enumerate([*PACKS, *STATIONS]):
        is_radio = group >= len(PACKS)
        key = f"Streams/Bank_{group_name}" if is_radio else f"SFX/{group_name}/Pak_{group_name}"
        manifest = available.get(key.casefold())
        if not manifest:
            if require_all:
                raise ValueError(f"Missing group manifest {key} under {root}")
            if slot_plan is not None:
                groups[group_name] = {"unavailableManifest": key}
            continue
        missing_banks = []
        if is_radio:
            banks = [(group - len(PACKS), read_references(manifest, "Sounds"))]
        else:
            banks = []
            for bank, ref in enumerate(read_references(manifest, "Banks")):
                pair = available.get(ref.casefold()) if ref else None
                if pair:
                    banks.append((bank, read_references(pair, "Sounds")))
                elif ref:
                    missing_banks.append(ref)
        stats = {"present": 0, "missing": 0, "null": 0, "indexedSlots": sum(len(sounds) for _, sounds in banks)}
        groups[group_name] = stats
        if missing_banks and slot_plan is not None:
            stats["unavailableBankManifests"] = missing_banks
        first = None
        examples = {}
        for bank, refs in banks:
            # Holes only demonstrate stable indexing when paired with a later
            # sound in the same authored bank or station.
            pending = {}
            for offset, path in enumerate(refs):
                slot = offset + int(is_radio)
                file = available.get(path.casefold()) if path else None
                status = "present" if file else "missing" if path else "null"
                stats[status] += 1
                if slot_plan is not None:
                    print(group, bank, slot, int(file is not None), path or "None", file=slot_plan)
                case = {"group": group_name, "sdkGroup": group, "bank": bank, "index": slot, "sample": path, "status": status}
                if file:
                    if first is None:
                        first = case
                    for reason, hole in pending.items():
                        examples.setdefault(reason + "Pair", (hole, case))
                    pending.clear()
                else:
                    pending[status] = case
                    examples.setdefault(status, case)
        if require_all and first is None:
            raise ValueError(f"No complete sample available for {group_name}")
        if first:
            cases.append(first)
        for reason in ("null", "missing"):
            candidates = examples.get(reason + "Pair", (examples.get(reason),))
            for case in candidates:
                if case and case not in cases:
                    cases.append(case)
    if slot_plan is not None and not any(g.get("indexedSlots") for g in groups.values()):
        raise ValueError(f"No authored slots found under {root}")
    if slot_plan is None and (not cases or not any(c["status"] == "present" for c in cases)):
        raise ValueError(f"No playable samples found under {root}")
    return cases, groups
