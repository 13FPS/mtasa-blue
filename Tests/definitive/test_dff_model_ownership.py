"""Verify DFF source ownership, restoration and shutdown through the real Lua restore callback."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
import tempfile
from pathlib import Path
from uuid import uuid4

from test_lua_camera_bindings import definition, msvc_environment

ROOT = Path(__file__).resolve().parents[2]
LOGIC = ROOT / "Client/mods/deathmatch/logic"
HOST = Path(__file__).with_name("DffModelOwnershipTests.cpp")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    args = parser.parse_args()
    output = ROOT / "Build/mta-dff-model-ownership" / uuid4().hex
    scratch = ROOT / "Build/tmp/dff-model-ownership"
    output.mkdir(parents=True)
    scratch.mkdir(parents=True, exist_ok=True)
    inputs = {}

    def track(path):
        inputs[str(path.relative_to(ROOT))] = hashlib.sha256(path.read_bytes()).hexdigest()
        return path

    with tempfile.TemporaryDirectory(dir=scratch) as name:
        work = Path(name)
        env = msvc_environment(args.arch)
        env.update(TEMP=name, TMP=name)
        for header in ("CClientDFF.h", "CClientDFFManager.h"):
            text = track(LOGIC / header).read_text().replace('#include "CClientEntity.h"', "")
            (work / header).write_text(text)
        shutil.copyfile(track(LOGIC / "CClientModelBinding.h"), work / "CClientModelBinding.h")
        for header in ("CClientCommon.h", "CClientGame.h", "CClientManager.h", "game/CGame.h", "game/CModelInfo.h"):
            path = work / header
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("#pragma once\n")
        dff = track(LOGIC / "CClientDFF.cpp").read_text()
        manager = track(LOGIC / "CClientDFFManager.cpp").read_text()
        lua = track(LOGIC / "luadefs/CLuaEngineDefs.cpp").read_text()
        methods = [dff[dff.index("namespace\n{"):dff.index("CClientDFF::CClientDFF(")]]
        for method in ("CClientDFF::~CClientDFF", "void CClientDFF::ReleaseClump", "void CClientDFF::UnloadDFF", "void CClientDFF::RestoreModels",
                       "bool CClientDFF::HasReplaced", "bool CClientDFF::RestoreModel", "bool CClientDFF::InternalRestoreModel",
                       "bool CClientDFF::ReplaceModel", "bool CClientDFF::DoReplaceModel", "bool CClientDFF::ReplaceObjectModel",
                       "bool CClientDFF::ReplaceVehicleModel", "bool CClientDFF::ReplacePedModel", "bool CClientDFF::ReplaceWeaponModel",
                       "bool CClientDFF::InstallClump"):
            methods.append(definition(dff, method + "("))
        methods.append(manager[manager.index("CClientDFFManager::CClientDFFManager("):])
        classic = track(ROOT / "Client/game_sa/CModelInfoSA.cpp").read_text()
        methods.append(definition(classic, "bool CModelInfoSA::SetCustomModel("))
        track(ROOT / "Client/game_sa/CModelInfoSA.h")
        methods.append(definition(lua, "int CLuaEngineDefs::EngineRestoreModel("))
        (work / "dff-production.inl").write_text("\n\n".join(methods))
        track(ROOT / "Client/sdk/game/CModelClumpSource.h")
        track(ROOT / "Client/sdk/game/CModelInfoLookup.h")
        track(Path(__file__).resolve())
        track(Path(__file__).with_name("test_lua_camera_bindings.py"))
        track(HOST)
        for header in ("lua.h", "luaconf.h", "lauxlib.h"):
            track(ROOT / "vendor/lua/src" / header)
        package = ROOT / "Bin/mods/deathmatch"
        if args.arch == "x64":
            package /= "x64"
        lua_lib = track(package / "lua5.1c.lib")
        shutil.copyfile(track(package / "lua5.1c.dll"), work / "lua5.1c.dll")
        compiler = shutil.which("cl.exe", path=env["PATH"])
        command = [compiler, "/nologo", "/W4", "/EHsc", "/std:c++17", "/I" + name, "/I" + str(ROOT / "Client/sdk"), "/I" + str(ROOT / "vendor/lua/src"),
                   str(HOST), "/Fe:host.exe", "/link", str(lua_lib)]
        result = {"arch": args.arch, "inputs": inputs}
        for stage, cmd in (("compile", command), ("execute", [str(work / "host.exe")])):
            run = subprocess.run(cmd, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            (output / (stage + ".log")).write_bytes(run.stdout)
            result[stage] = run.returncode
            if run.returncode:
                break
        result["success"] = result.get("execute") == 0
        if result["success"]:
            result["checks"] = int(re.search(rb"Passed (\d+) DFF lifecycle checks", run.stdout)[1])
        (output / "verification.json").write_text(json.dumps(result, indent=2) + "\n")
        print(output / "verification.json")
        return 0 if result["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
