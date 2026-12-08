"""Exercise the Deathmatch bounds consumers and Lua callbacks with the packaged Lua VM."""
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
    parser.add_argument("--arch", choices=("x64", "x86"), default="x64")
    arch = parser.parse_args().arch
    out = ROOT / "Build/definitive-recovery/client-model-bounds" / uuid4().hex
    out.mkdir(parents=True)
    record = {"arch": arch, "success": False, "inputs": {}}
    logic = ROOT / "Client/mods/deathmatch/logic"
    sdk = ROOT / "Client/sdk/game"
    host = Path(__file__).with_name("ClientModelBoundsTests.cpp").resolve()

    def source(path):
        record["inputs"][path.relative_to(ROOT).as_posix()] = sha(path)
        return path.read_text(encoding="utf-8-sig")

    try:
        with tempfile.TemporaryDirectory(dir=out) as temp:
            work = Path(temp)
            for path in (Path(__file__).resolve(), host, host.with_name("test_lua_camera_bindings.py"),
                         sdk / "CModelInfoLookup.h", *(ROOT / "Shared/sdk" / name for name in
                                                      ("CVector.h", "CVector4D.h", "CSphere.h", "CMatrix.h", "SharedUtil.IntTypes.h")),
                         *(ROOT / "vendor/lua/src" / name for name in ("lua.h", "lauxlib.h", "luaconf.h"))):
                source(path)
            layout = definition(source(sdk / "CModelInfo.h"), "class CBoundingBox\n")
            kinds = definition(source(logic / "CClientEntity.h"), "enum eClientEntityType\n")
            (work / "BoundsLayout.inl").write_text(layout + ";\n" + kinds + ";")
            inheritance = []
            for name in ("CClientPlayer", "CClientWeapon"):
                declaration = re.search(r"^class " + name + r" final : public \w+$", source(logic / (name + ".h")), re.M)
                if not declaration:
                    raise ValueError("Missing client inheritance declaration for " + name)
                inheritance.append(declaration[0] + " {};")
            (work / "DerivedEntities.inl").write_text("\n".join(inheritance))
            bounds = source(sdk / "CModelInfoBounds.h")
            (work / "ModelBounds.inl").write_text("namespace MtaGame {\n" + definition(bounds, "inline std::optional<CBoundingBox> ReadModelBounds(") + "\n}")

            static = source(logic / "CStaticFunctionDefinitions.cpp")
            lua = source(logic / "luadefs/CLuaElementDefs.cpp")
            common = source(logic / "lua/LuaCommon.cpp")
            names = ("GetElementBoundingBox", "GetElementRadius", "GetElementDistanceFromCentreOfMassToBaseOfModel")
            methods = [definition(static, "static std::optional<CBoundingBox> GetElementModelBounds(")]
            for name in names:
                body = definition(static, "bool CStaticFunctionDefinitions::" + name + "(")
                if ")\ntry\n" in body:
                    # A function-try-block includes the handler following the first body.
                    body += "\n" + definition(static[static.index(body) + len(body):].lstrip(), "catch (const std::runtime_error&)")
                methods.append(body)
            methods.extend(definition(common, signature) for signature in
                           ("void lua_getclass(", "bool lua_isclass(", "void lua_pushvector(lua_State* luaVM, const CVector&"))
            methods.extend(definition(lua, "int CLuaElementDefs::" + name + "(") for name in (*names, "OOP_GetElementBoundingBox"))
            math = source(ROOT / "Shared/sdk/SharedUtil.Math.h")
            methods.extend(definition(math, "inline bool " + name + "(") for name in ("DefinitelyLessThan", "DefinitelyGreaterThan", "EssentiallyEqual"))
            for entity in ("Ped", "Vehicle", "Object", "Building"):
                name = "CClient" + entity
                cpp = source(logic / (name + ".cpp"))
                methods.append(definition(cpp, "float " + name + "::GetDistanceFromCentreOfMassToBaseOfModel("))
                if entity != "Building":
                    methods.append(definition(cpp, "CSphere " + name + "::GetWorldBoundingSphere("))
                if entity == "Vehicle":
                    methods.extend(definition(cpp, signature + "(") for signature in
                                   ("bool CClientVehicle::IsInWater", "float CClientVehicle::GetDistanceFromGround", "bool CClientVehicle::IsOnGround"))
            (work / "Consumers.inl").write_text("\n".join(methods), encoding="utf-8")

            package = ROOT / "Bin/mods/deathmatch"
            if arch == "x64":
                package /= arch
            dll, lib = package / "lua5.1c.dll", package / "lua5.1c.lib"
            shutil.copyfile(dll, work / dll.name)
            record["runtime"] = {"dll": sha(dll), "importLibrary": sha(lib)}
            env = dict(msvc_environment(arch), TMP=temp, TEMP=temp)
            cl = Path(env["VCTOOLSINSTALLDIR"]) / "bin/Hostx64" / arch / "cl.exe"
            includes = [work, ROOT / "Client/sdk", ROOT / "Shared/sdk", ROOT / "vendor/lua/src"]
            compile_cmd = [cl, "/nologo", "/W4", "/WX", "/std:c++20", "/EHsc", "/DMTA_CLIENT", "/DLUA_BUILD_AS_DLL", "/DMTA_RELEASE",
                           *["/I" + str(path) for path in includes], host, "/Fe:test.exe", "/link", lib]
            for phase, cmd in (("compile", compile_cmd), ("execute", [work / "test.exe"])):
                log = out / (phase + ".log")
                with log.open("wb") as stream:
                    subprocess.run(cmd, cwd=work, env=env, stdout=stream, stderr=subprocess.STDOUT, timeout=90, check=True)
            result = re.fullmatch(r"passed (\d+) checks on (\d+) entity types, (\d+)-bit", log.read_text().strip())
            if not result or int(result[2]) != 7 or int(result[3]) != (64 if arch == "x64" else 32):
                raise ValueError("Unexpected coverage or host architecture")
            if sha(work / dll.name) != record["runtime"]["dll"] or any(sha(ROOT / p) != h for p, h in record["inputs"].items()):
                raise ValueError("Inputs changed during execution")
            record.update(success=True, checks=int(result[1]), entityTypes=int(result[2]))
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        record["error"] = str(error)
    receipt = out / "result.json"
    receipt.write_text(json.dumps(record, indent=2) + "\n")
    print(receipt)
    return int(not record["success"])


if __name__ == "__main__":
    raise SystemExit(main())
