"""Verify the public Lua spectrum against an independent BASS read of authored PCM on Windows."""
import argparse
import hashlib
import json
import math
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path
from uuid import uuid4

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_lua_camera_bindings import ROOT, definition, msvc_environment, sha


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), default="x64")
    parser.add_argument("--upper-band-control", action="store_true", help="Run the valid eight-band tone comparison only")
    parser.add_argument("--source-commit", help="Use historical production code for the upper-band comparison")
    args = parser.parse_args()
    if args.source_commit and (not args.upper_band_control or not re.fullmatch(r"[a-fA-F0-9]{7,40}", args.source_commit)):
        parser.error("--source-commit requires a hexadecimal commit and --upper-band-control")
    out = ROOT / "Build/mta-lua-sound-fft" / uuid4().hex
    out.mkdir(parents=True)
    scratch = ROOT / "Build/tmp/lua-sound-fft"
    scratch.mkdir(parents=True, exist_ok=True)
    record = {"success": False, "architecture": args.arch, "inputs": {}, "referenceInputs": {}, "upperBandControl": args.upper_band_control,
              "scope": "Production FFT getters and Lua table writer with packaged Lua/BASS. Sound and voice consume independent WAV decoders; "
                       "the host supplies the element pointers and the voice active flag."}
    commit = None
    if args.source_commit:
        commit = subprocess.check_output(["git", "rev-parse", "--verify", args.source_commit + "^{commit}"], cwd=ROOT, text=True).strip()
        record["sourceCommit"] = commit

    def source(name, use_revision=False):
        if use_revision and commit:
            data = subprocess.check_output(["git", "show", commit + ":" + name], cwd=ROOT)
            record["referenceInputs"][name] = hashlib.sha256(data).hexdigest()
        else:
            data = (ROOT / name).read_bytes()
            record["inputs"][name] = hashlib.sha256(data).hexdigest()
        return data.decode("utf-8-sig").replace("\r\n", "\n")

    try:
        env = msvc_environment(args.arch)
        with tempfile.TemporaryDirectory(dir=scratch) as tmp:
            work = Path(tmp)
            env.update(TEMP=tmp, TMP=tmp)
            logic = "Client/mods/deathmatch/logic/"
            methods = [definition(source(logic + cls + ".cpp", True), "float* " + cls + "::GetFFTData(")
                       for cls in ("CBassAudio", "CClientSound", "CClientPlayerVoice")]
            static = source(logic + "CStaticFunctionDefinitions.cpp", True)
            lua = source(logic + "luadefs/CLuaAudioDefs.cpp", True)
            if not re.search(r'\{"getSoundFFTData",\s*ArgumentParserWarn<\w+,\s*GetSoundFFTData>}', lua):
                raise ValueError("Missing registered FFT binding")
            if "static float* GetFFTBandPeaks(" in static:
                methods.extend([definition(static, "static float* GetFFTBandPeaks("),
                                definition(static, "float* CStaticFunctionDefinitions::GetSoundFFTData(CClientSound&"),
                                definition(static, "float* CStaticFunctionDefinitions::GetSoundFFTData(CClientPlayer&")])
            if "static std::unique_ptr<float[]> ProcessFFTData(" in lua:
                methods += [definition(lua, "static bool IsValidFFTBandCount("), definition(lua, "static std::unique_ptr<float[]> ProcessFFTData(")]
            methods.append(definition(lua, "auto CLuaAudioDefs::GetSoundFFTData("))
            (work / "FftMethods.inl").write_text("\n".join(methods))
            base = "Shared/mods/deathmatch/logic/lua/"
            basic = source(base + "LuaBasic.h")
            pushes = [definition(basic, f"inline void Push(lua_State* L, {kind} value)") for kind in ("int", "float", "bool")]
            pushes.append(definition(basic, "template <typename K, typename V>\n    void Push(lua_State* L, const std::unordered_map<K, V>& val)\n"))
            (work / "FftLuaPush.inl").write_text("\n".join(pushes))
            writer = source(base + "CLuaFunctionParser.h")
            (work / "FftResultWriter.inl").write_text("template <typename... Ts>\n" + definition(writer, "int PushResult(lua_State* L, const std::variant<Ts...>& result)") +
                                                      "\ntemplate <typename T>\n" + definition(writer, "int PushResult(lua_State* L, const T& value)"))
            record["pcm"] = {}
            for name in ("tone", "silence"):
                samples = [round(16000 * math.sin(2 * math.pi * 3 * i / 8)) for i in range(8)] if name == "tone" else [0] * 8
                path = work / (name + ".wav")
                with wave.open(str(path), "wb") as wav:
                    wav.setparams((1, 2, 32768, 0, "NONE", "not compressed"))
                    wav.writeframes(struct.pack("<8h", *samples) * 4096)
                record["pcm"][name] = sha(path)

            arch = args.arch
            package = ROOT / "Bin/mods/deathmatch" / ("x64" if arch == "x64" else "")
            audio = package if arch == "x64" else ROOT / "Shared/data/MTA San Andreas/MTA"
            libs = [package / "lua5.1c.lib", ROOT / "vendor/bass/lib" / ("x64" if arch == "x64" else "") / "bass.lib"]
            for dll in (package / "lua5.1c.dll", audio / "bass.dll"):
                shutil.copyfile(dll, work / dll.name)
                record["inputs"][dll.relative_to(ROOT).as_posix()] = sha(dll)
                assert sha(work / dll.name) == sha(dll)
            host = Path(__file__).with_name("LuaSoundFftTests.cpp")
            for path in (host, Path(__file__), Path(__file__).with_name("test_lua_camera_bindings.py"), ROOT / "vendor/bass/bass.h",
                         ROOT / "vendor/lua/src/lauxlib.h", ROOT / "vendor/lua/src/lua.h", ROOT / "vendor/lua/src/luaconf.h", *libs):
                record["inputs"][path.relative_to(ROOT).as_posix()] = sha(path)
            compiler = Path(env["VCTOOLSINSTALLDIR"]) / "bin/Hostx64" / arch / "cl.exe"
            command = [compiler, "/nologo", "/std:c++20", "/EHsc", "/MT", "/O2", "/DNOMINMAX", "/DLUA_BUILD_AS_DLL",
                       "/I" + str(ROOT / "vendor/lua/src"), "/I" + str(ROOT / "vendor/bass"), "/I" + str(work), host, "/Fe:fft.exe", "/link", *libs]
            execute = [work / "fft.exe", *(["--upper-band-control"] if args.upper_band_control else [])]
            for stage, cmd in (("compile", command), ("execute", execute)):
                proc = subprocess.run(cmd, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
                (out / (stage + ".log")).write_bytes(proc.stdout)
                record[stage] = proc.returncode
                if proc.returncode:
                    break
            assert record["compile"] == 0, "Compilation failed"
            log = (out / "execute.log").read_text()
            if args.upper_band_control:
                record["upperBandPeaks"] = {name: float(value) for name, value in re.findall(r"^upper-band-control (\w+) peak=([^\s]+)$", log, re.M)}
                assert set(record["upperBandPeaks"]) == {"sound", "player"}
            else:
                expected = {f"PASS {element} {file}.wav 7 FFT lengths, 6 table shapes each" for element in ("sound", "player") for file in ("tone", "silence")}
                assert set(log.splitlines()) == expected | {"PASS 9 unavailable or invalid requests"}, log
                record.update(tableQueries=168, failureQueries=9)
            assert all(sha(ROOT / name) == digest for name, digest in record["inputs"].items()), "Inputs changed during verification"
            record["success"] = record["execute"] == 0
    except (OSError, ValueError, AssertionError, RuntimeError) as error:
        record["failure"] = str(error)
    receipt = out / "result.json"
    receipt.write_text(json.dumps(record, indent=2) + "\n")
    print(receipt)
    return int(not record["success"])


if __name__ == "__main__":
    raise SystemExit(main())
