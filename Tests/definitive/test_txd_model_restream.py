"""Verify TXD imports and destruction when model slots change during stream-out callbacks."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from uuid import uuid4

from test_lua_camera_bindings import definition, msvc_environment

ROOT = Path(__file__).resolve().parents[2]
LOGIC = ROOT / "Client/mods/deathmatch/logic"
HOST = Path(__file__).with_name("TxdModelRestreamTests.cpp")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    args = parser.parse_args()
    runner = Path(__file__).resolve()
    inputs = [runner, runner.with_name("test_lua_camera_bindings.py"), HOST, LOGIC / "CClientTXD.cpp", LOGIC / "CClientModelBinding.h",
              ROOT / "Client/sdk/game/CModelInfoLookup.h"]
    output = ROOT / "Build/mta-txd-model-restream" / uuid4().hex
    scratch = ROOT / "Build/tmp/txd-model-restream"
    output.mkdir(parents=True)
    scratch.mkdir(parents=True, exist_ok=True)
    result = {"arch":args.arch, "inputs":{str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs}}
    with tempfile.TemporaryDirectory(dir=scratch) as name:
        work = Path(name)
        (work / "game").mkdir()
        # The host provides the test game, client managers and model directory.
        for header in ("CClientCommon.h", "CClientGame.h", "CClientManager.h", "game/CGame.h", "game/CModelInfo.h"):
            (work / header).write_text("#pragma once\n")
        (work / "CClientModelBinding.h").write_bytes((LOGIC / "CClientModelBinding.h").read_bytes())
        txd = (LOGIC / "CClientTXD.cpp").read_text()
        methods = [definition(txd, s + "(") for s in ("CClientTXD::~CClientTXD", "bool CClientTXD::Import", "void CClientTXD::Restream")]
        (work / "txd-production.inl").write_text("\n\n".join(methods))
        env = msvc_environment(args.arch)
        env.update(TEMP=name, TMP=name)
        compiler = shutil.which("cl.exe", path=env["PATH"])
        commands = [("compile", [compiler, "/nologo", "/W4", "/EHsc", "/std:c++17", "/I" + name, "/I" + str(ROOT / "Client/sdk"),
                                 str(HOST), "/Fe:host.exe"]), ("execute", [str(work / "host.exe")])]
        for stage, cmd in commands:
            run = subprocess.run(cmd, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
            (output / (stage + ".log")).write_bytes(run.stdout)
            result[stage] = run.returncode
            if run.returncode:
                break
    result["success"] = result.get("execute") == 0
    (output / "result.json").write_text(json.dumps(result, indent=2) + "\n")
    print(output / "result.json")
    return 0 if result["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
