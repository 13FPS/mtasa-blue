"""Construct a procedural UE4 cue and compare its full rendered timeline to original Ogg samples."""
from array import array
import bisect
import ctypes
import math
from pathlib import Path
import struct
import wave

from cooked_audio_fixture import BANK, FEET, GENERIC, integers, package_exports, references, synthetic_ogg, wave as write_wave
from retail_cooked_audio_fixture import read_references, write_original_ogg


def f32(value):
    return struct.unpack("<f", struct.pack("<f", value))[0]


def synthetic(root, damage=None):
    references(root, FEET, "GTASoundPak", "Banks", [BANK])
    references(root, BANK, "GTASoundBank", "Sounds", [GENERIC])
    start, loop = GENERIC + "_Start", GENERIC + "_Loop"
    write_wave(root, start, synthetic_ogg(3))
    write_wave(root, loop, synthetic_ogg(1))
    paths = [f"/Game/SanAndreas/Audio/{p}.{Path(p).name}" for p in (start, loop)]
    fields = ["FirstNode", "ObjectProperty", "SoundWaveAssets", "ArrayProperty", "StructProperty", "CachedSoundWaveAsset",
              "SoundAsset", "SoftObjectProperty", "Duration", "ActualStartTime", "FloatProperty", "TotalNumFrames", "UInt32Property",
              "BoolProperty", "bExistsInSoundBank", "VolumeMultiplier", *paths]
    def prop(name, field, kind, value, extra=b""):
        return name(field) + name(kind) + integers(len(value), 0) + extra + b"\0" + value
    def cue(name):
        return (prop(name, "FirstNode", "ObjectProperty", integers(1 if damage == "cycle" else 2)) +
                prop(name, "VolumeMultiplier", "FloatProperty", struct.pack("<f", 1)) + name("None") + integers(0) + b"\x01\0")
    def player(name):
        rows = b""
        second_start = {"overlap": 0.015, "negative-time": -0.035, "nan-time": math.nan}.get(damage, 0.035)
        # Trim the first 48 kHz stereo leaf to 1200 frames; leave a 480-frame
        # authored gap before 800 mono frames upsampled from 16 to 48 kHz.
        for path, duration, begin, count in zip(paths, (0.025, 0.05), (0., second_start), (1200, 800)):
            rows += (prop(name, "Duration", "FloatProperty", struct.pack("<f", duration)) +
                     prop(name, "ActualStartTime", "FloatProperty", struct.pack("<f", begin)) +
                     prop(name, "TotalNumFrames", "UInt32Property", integers(count)) +
                     prop(name, "SoundAsset", "SoftObjectProperty", name(path) + integers(0)) + name("None"))
        tagged = prop(name, "SoundWaveAssets", "StructProperty", rows, name("CachedSoundWaveAsset") + bytes(16))
        return (prop(name, "SoundWaveAssets", "ArrayProperty", integers(2) + tagged, name("StructProperty")) +
                prop(name, "bExistsInSoundBank", "BoolProperty", b"", b"\1") + name("None") + integers(0) + b"\x01\0")
    node = "SoundNodeProceduralWavePlayer"
    exports = [("/Script/Engine", "SoundCue", Path(GENERIC).name, 0, 0, cue),
               ("/Script/Engine" if damage == "foreign-class" else "/Script/GTABase", node, node, 1, 0 if damage == "foreign-outer" else 1, player)]
    package_exports(root, GENERIC, exports, fields)
    return (0, 0, 0), 48000, 2, 4080, [(start, 0, 1200, []), (loop, 1680, 800, [])]


def stock(root):
    # Independent reference measurements from the authored cue fields and leaf
    # Ogg granules. MERC's replacement loop encodes 79,122 frames at 44,100 Hz;
    # the authored 12,862 frames at 11,025 Hz select the first 51,448.
    cases = [
        ("90S_P", 1, 1, 44100, 52751, [("_Start", 0, 23990, []), ("_Loop", 23990, 11739, [])]),
        ("MERC_P", 80, 1, 44100, 123420, [("_Start", 0, 71972, []), ("_Loop", 71972, 51448, [])]),
        ("HORN", 67, 12, 11048, 6929, [("_Loop", 0, 6929, [(f32(-0.000151), 0.), (f32(0.005421996), f32(0.00646674633)), (f32(0.05), 1.)])])]
    pak = read_references(root / "SFX/GENRL/Pak_GENRL.uasset", "Banks")
    for bank_name, bank, slot, rate, frames, parts in cases:
        bank_path = pak[bank]
        assert Path(bank_path).name.casefold() == ("bank_" + bank_name).casefold()
        cue = read_references((root / bank_path).with_suffix(".uasset"), "Sounds")[slot]
        assert cue.casefold() == f"SFX/GENRL/{bank_name}/S_{slot:03}".casefold()
        yield bank_name, ((1, bank, slot), rate, 1, frames, [(cue + suffix, at, n, gain) for suffix, at, n, gain in parts])


class BassReference:
    def __init__(self, path):
        self.bass = ctypes.WinDLL(str(path))
        uint = ctypes.c_uint32
        for name, result, args in (
            ("BASS_Init", ctypes.c_int, [ctypes.c_int, uint, uint, ctypes.c_void_p, ctypes.c_void_p]),
            ("BASS_Free", ctypes.c_int, []),
            ("BASS_StreamCreateFile", uint, [uint, ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, uint]),
            ("BASS_ChannelGetData", uint, [uint, ctypes.c_void_p, uint]),
            ("BASS_StreamFree", ctypes.c_int, [uint])):
            fn = getattr(self.bass, name)
            fn.restype, fn.argtypes = result, args
        if not self.bass.BASS_Init(0, 44100, 0, None, None):
            raise RuntimeError("Reference BASS initialization failed")

    def decode(self, raw):
        buf = ctypes.create_string_buffer(raw)
        stream = self.bass.BASS_StreamCreateFile(1, buf, 0, len(raw), 0x200000)
        if not stream:
            raise ValueError("Reference BASS could not decode the selected bytes")
        dest, pcm = ctypes.create_string_buffer(16384), bytearray()
        try:
            while True:
                n = self.bass.BASS_ChannelGetData(stream, dest, len(dest))
                if n in (0, 0xffffffff):
                    break
                pcm += dest.raw[:n]
        finally:
            self.bass.BASS_StreamFree(stream)
        samples = array("h")
        samples.frombytes(pcm)
        return samples


def compare(root, case, output, bass):
    _, rate, channels, frames, parts = case
    with wave.open(str(output), "rb") as wav:
        if (wav.getframerate(), wav.getnchannels(), wav.getnframes(), wav.getsampwidth()) != (rate, channels, frames, 2):
            raise ValueError(f"{output.name} has unexpected PCM metadata {wav.getparams()}")
        payload = wav.readframes(frames)
    actual = bass.decode(output.read_bytes())
    if len(actual) != frames * channels or actual.tobytes() != payload:
        raise ValueError("BASS WAV playback and the returned PCM payload differ")
    target = array("h", [0]) * (frames * channels)
    previous_end = 0
    for path, at, source_frames, gains in parts:
        original = output.with_suffix(".ogg")
        write_original_ogg(root, path, original)
        raw = original.read_bytes()
        ident = raw.index(b"\x01vorbis")
        source_channels, source_rate = struct.unpack_from("<BI", raw, ident + 11)
        source = bass.decode(raw)
        if len(source) < source_frames * source_channels:
            raise ValueError(f"{path} ended before the authored content")
        count = round(source_frames * rate / source_rate)
        if any(actual[previous_end * channels:at * channels]):
            raise ValueError(f"{output.name} contains signal inside the authored gap before {path}")
        previous_end = at + count
        times = [k[0] for k in gains]
        for i in range(count):
            # Use rational sample indices, independently of the timeline
            # renderer. The reference receives all placements in output frames.
            left, frac = divmod(i * source_rate, rate)
            right = min(left + 1, source_frames - 1)
            gain = 1.
            if gains:
                t = i / rate
                hi = bisect.bisect_right(times, t)
                if 0 < hi < len(gains):
                    time0, g0 = gains[hi - 1]
                    time1, g1 = gains[hi]
                    gain = g0 + (g1 - g0) * (t - time0) / (time1 - time0)
                else:
                    gain = gains[-1 if hi else 0][1]
            for c in range(channels):
                lane = c if source_channels > 1 else 0
                a, b = source[left * source_channels + lane], source[right * source_channels + lane]
                target[(at + i) * channels + c] = round((a + (b - a) * frac / rate) * gain)
    if not any(target):
        raise ValueError("reference cue is silent")
    errors = [abs(a - b) for a, b in zip(actual, target)]
    maximum = max(errors)
    if maximum > 1:
        i = errors.index(maximum)
        raise ValueError(f"{output.name} differs at frame {i // channels} lane {i % channels}: expected {target[i]}, got {actual[i]}")
    return {"rate": rate, "channels": channels, "frames": frames, "comparedSamples": len(target), "maxPcmError": maximum}
