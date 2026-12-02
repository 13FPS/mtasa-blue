"""Exercise the actual camera projection, Lua callbacks and cursor handlers with owned view data."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from uuid import uuid4

from test_lua_camera_bindings import definition, msvc_environment, sha


ROOT = Path(__file__).resolve().parents[2]
HOST = Path(__file__).with_name("CameraProjectionTests.cpp")
LOGIC = "Client/mods/deathmatch/logic/"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    parser.add_argument("--core-reference", help="Exercise the two graphics methods from this Git revision over the owned view data")
    args = parser.parse_args()
    if args.core_reference and not re.fullmatch(r"[a-fA-F0-9]{7,40}", args.core_reference):
        parser.error("Expected a hexadecimal Git object name")
    out = ROOT / "Build/mta-camera-projection" / uuid4().hex
    out.mkdir(parents=True)
    record = {"success": False, "architecture": args.arch, "inputs": {}, "coreReference": args.core_reference,
              "scope": "Production projection, Lua and mouse handlers over owned transform, viewport, window, events, raycast and packet receivers."}

    def read(rel):
        path = ROOT / rel
        record["inputs"][rel] = sha(path)
        return path.read_text(encoding="utf-8-sig")

    try:
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            work = Path(tmp)
            env = msvc_environment(args.arch)
            env.update(TMP=tmp, TEMP=tmp)
            def write(name, code):
                (work / name).write_text(code, encoding="utf-8")

            sdk = read("Client/sdk/core/CGraphicsInterface.h")
            methods = re.findall(r"^\s*virtual\s+([^;]+?)\s*= 0;", sdk, re.M)
            exercised = {"CalcWorldCoors", "CalcScreenCoors", "GetViewportWidth", "GetViewportHeight"}
            write("GraphicsStubs.inl", "\n".join(sig + " override { std::abort(); }" for sig in methods if re.search(r"(\w+)\(", sig)[1] not in exercised))
            read("Client/sdk/core/CCameraProjection.h")
            misc = read("Shared/sdk/SharedUtil.Misc.h")
            write("SDKHelpers.inl", definition(misc, "class SColor\n") + ";\ntemplate<class T>\n" + definition(misc, "T Clamp("))
            core_path = "Client/core/Graphics/CGraphics.cpp"
            core = read(core_path)
            if args.core_reference:
                commit = subprocess.check_output(["git", "rev-parse", "--verify", args.core_reference + "^{commit}"], cwd=ROOT, text=True).strip()
                old = subprocess.check_output(["git", "show", commit + ":" + core_path], cwd=ROOT)
                core = old.decode("utf-8-sig").replace("\r\n", "\n")
                record.update(coreReference=commit, coreReferenceSourceSha256=hashlib.sha256(old).hexdigest())
            core = "\n".join(definition(core, "void CGraphics::" + name + "(") for name in ("CalcWorldCoors", "CalcScreenCoors"))
            # Only supply the three *inputs* to Classic. The shipping math and D3DX inverse remain intact.
            for native, owned in (("(float*)(0xB6FA2C)", "view"), ("(DWORD*)(0xC17044)", "&screenWidth"), ("(DWORD*)(0xC17048)", "&screenHeight")):
                if core.count(native) != 2:
                    raise ValueError("Classic input changed; review its test replacement")
                core = core.replace(native, owned)
            if "0x" in re.sub(r"/\*.*?\*/|//[^\n]*", "", core, flags=re.S):
                raise ValueError("Unexpected address in test body")
            write("GraphicsMethods.inl", core)
            static = read(LOGIC + "CStaticFunctionDefinitions.cpp")
            lua = read(LOGIC + "luadefs/CLuaWorldDefs.cpp")
            cursor = read(LOGIC + "lua/CLuaFunctionDefs.Input.cpp")
            events = read(LOGIC + "CClientGame.cpp")
            write("Nametags.inl", definition(read(LOGIC + "CNametags.cpp"), "void CNametags::DrawTagForPlayer("))
            names = ("GetWorldFromScreenPosition", "GetScreenFromWorldPosition")
            for name in names:
                if '{"g' + name[1:] + '", ' + name + '}' not in lua:
                    raise ValueError("Missing world callback: " + name)
            if '{"getCursorPosition", CLuaFunctionDefs::GetCursorPosition}' not in read(LOGIC + "lua/CLuaManager.cpp"):
                raise ValueError("Missing cursor callback")
            write("ClientMethods.inl", "\n".join([definition(static, "bool CStaticFunctionDefinitions::" + name + "(") for name in (*names, "GetCursorPosition")] +
                                                [definition(lua, "int CLuaWorldDefs::" + name + "(") for name in names] +
                                                [definition(cursor, "int CLuaFunctionDefs::GetCursorPosition("),
                                                 definition(events, "static void PushCursorWorldPosition("),
                                                 definition(events, "bool CClientGame::ProcessMessageForCursorEvents(")]))
            for path in (HOST, Path(__file__), Path(__file__).with_name("test_lua_camera_bindings.py")):
                record["inputs"][path.relative_to(ROOT).as_posix()] = sha(path)
            package = ROOT / "Bin/mods/deathmatch" / ("x64" if args.arch == "x64" else "")
            dll, lib = package / "lua5.1c.dll", package / "lua5.1c.lib"
            shutil.copyfile(dll, work / dll.name)
            record.update(luaSha256=sha(work / dll.name), luaLibrarySha256=sha(lib))
            sdk_dir = Path(os.environ["DXSDK_DIR"])
            include_dirs = (work, ROOT / "Shared/sdk", ROOT / "Client/sdk", ROOT / "vendor/lua/src", sdk_dir / "Include")
            flags = ["/nologo", "/std:c++20", "/EHsc", "/O2", "/DNOMINMAX", "/DLUA_BUILD_AS_DLL"]
            compile_cmd = [shutil.which("cl.exe", path=env["PATH"]), *flags, *["/I" + str(p) for p in include_dirs], str(HOST), "/Fetest.exe", "/link",
                           str(sdk_dir / "Lib" / args.arch / "d3dx9.lib"), str(lib)]
            for phase, cmd in (("compile", compile_cmd), ("execute", [work / "test.exe"])):
                proc = subprocess.run(cmd, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
                (out / (phase + ".log")).write_bytes(proc.stdout)
                record[phase] = proc.returncode
                if proc.returncode:
                    break
            if "execute" in record:
                results = re.findall(r"^(PASS|FAIL) (.+)$", (out / "execute.log").read_text(), re.M)
                record["cases"] = {name: status == "PASS" for status, name in results}
                if len(results) != len(record["cases"]) or len(results) != (25 if args.arch == "x64" else 29):
                    raise ValueError("Incomplete or duplicate cases")
                record["success"] = record["execute"] == 0 and all(record["cases"].values())
            if any(sha(ROOT / path) != digest for path, digest in record["inputs"].items()):
                raise ValueError("Projection fixture inputs changed during this run")
    finally:
        receipt = out / "result.json"
        receipt.write_text(json.dumps(record, indent=2) + "\n")
        print(receipt)
    return int(not record["success"])


if __name__ == "__main__":
    raise SystemExit(main())
