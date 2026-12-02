"""Verify the registered server camera Matrix callback with the Release Lua_Server package."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from uuid import uuid4

from test_lua_camera_bindings import ROOT, definition, msvc_environment, sha


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    parser.add_argument("--reference", help="Run the same cases against the callback from a Git revision")
    args = parser.parse_args()
    output = ROOT / "Build/mta-server-lua-camera-matrix" / (args.arch + "-" + uuid4().hex)
    output.mkdir(parents=True)
    record = dict(success=False, arch=args.arch, inputs={})

    def source(path):
        record["inputs"][path] = sha(ROOT / path)
        return (ROOT / path).read_text(encoding="utf-8-sig")

    try:
        env = msvc_environment(args.arch)
        project = "Server/mods/deathmatch/logic/"
        callback_path = project + "luadefs/CLuaCameraDefs.cpp"
        callback = source(callback_path)
        if args.reference:
            revision = subprocess.check_output(["git", "rev-parse", "--verify", args.reference + "^{commit}"], cwd=ROOT, text=True).strip()
            callback = subprocess.check_output(["git", "show", revision + ":" + callback_path], cwd=ROOT).decode("utf-8-sig").replace("\r\n", "\n")
            record["callbackRevision"] = revision
        if '{"setCameraMatrix", setCameraMatrix}' not in callback:
            raise ValueError("Missing server camera registration")
        common = source(project + "lua/LuaCommon.cpp")
        reader = source("Shared/sdk/CScriptArgReader.h")
        for path in ("Shared/mods/deathmatch/logic/CameraScriptShared.h", "Shared/mods/deathmatch/logic/lua/CLuaMatrix.h", "Shared/sdk/CMatrix.h",
                     "Shared/sdk/CVector.h", "Shared/sdk/LuaInlineUserdata.h", "Tests/definitive/ServerLuaCameraMatrixTests.cpp"):
            source(path)
        package = ROOT / "Bin/server" / ("x64" if args.arch == "x64" else "mods/deathmatch")
        dll, lib = package / "lua5.1.dll", package / "lua5.1.lib"
        record.update(luaModule=str(dll), luaSha256=sha(dll), luaImportLibrarySha256=sha(lib))
        compiler = Path(env["VCTOOLSINSTALLDIR"]) / "bin/Hostx64" / args.arch / "cl.exe"
        scratch = ROOT / "Build/tmp"
        scratch.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="server-lua-camera-", dir=scratch) as tmp:
            work = Path(tmp)
            env.update(TMP=tmp, TEMP=tmp)

            def run(label, command):
                result = subprocess.run(command, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                (output / (label + ".log")).write_bytes(result.stdout)
                result.check_returncode()
                return result.stdout.decode(errors="replace")

            methods = ("CScriptArgReader(lua_State* luaVM)", "~CScriptArgReader()", "template <typename T>\n    void ReadNumber(",
                       "template <typename T, typename U>\n    void ReadNumber(", "void ReadVector3D(CVector& outValue)",
                       "void ReadVector3D(CVector& outValue, const CVector& vecDefault)", "bool NextIs(", "bool NextIsNumber(", "bool NextIsString(",
                       "bool NextCouldBeNumber(", "void SetTypeError(", "void SetCustomError(", "bool IsReadFunctionPending() const",
                       "bool HasErrors(", "template <class T>\n    bool NextIsUserDataOfType(", "template <class T>\n    void InternalReadUserData(",
                       "template <class T>\n    void ReadUserData(T*& outValue)")
            (work / "ServerCameraReader.inl").write_text("\n".join(definition(reader, item) for item in methods))
            (work / "ServerMatrixUserdata.inl").write_text("\n".join(definition(common, item) for item in ("void lua_getclass(", "bool lua_isclass(", "void lua_pushmatrix(")))
            (work / "ServerCameraCallback.inl").write_text(definition(callback, "int CLuaCameraDefs::setCameraMatrix("))
            shutil.copyfile(dll, work / dll.name)
            includes = (work, ROOT / "Shared/sdk", ROOT / "Shared/mods/deathmatch/logic", ROOT / "vendor/lua/src")
            run("compile", [compiler, "/nologo", "/std:c++20", "/EHsc", "/MT", "/Gy", "/O2", "/DWIN32", "/DNOMINMAX", "/DMTA_SERVER",
                            "/DLUA_BUILD_AS_DLL", "/DMTA_RELEASE", *["/I" + str(p) for p in includes],
                            ROOT / "Tests/definitive/ServerLuaCameraMatrixTests.cpp", "/Fe:camera.exe", "/link", lib, "/OPT:REF"])
            exe = work / "camera.exe"
            imports = run("imports", [compiler.with_name("dumpbin.exe"), "/imports", exe]).lower()
            if "lua5.1.dll" not in imports or "lual_loadstring" not in imports or "netc.dll" in imports:
                raise ValueError("Unrecognised server test imports")
            result = run("execute", [exe])
            checks, bits = re.fullmatch(r"passed (\d+) server Lua checks, (\d+)-bit", result.strip()).groups()
            if int(bits) != (64 if args.arch == "x64" else 32):
                raise ValueError("Wrong executable architecture")
            record.update(success=True, checks=int(checks), hostSha256=sha(exe))
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        record["failure"] = str(error)
    receipt = output / "result.json"
    receipt.write_text(json.dumps(record, indent=2) + "\n")
    print(receipt)
    return 0 if record["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
