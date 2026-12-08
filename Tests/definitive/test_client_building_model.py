"""Compile the building manager's actual admission method for a controlled model directory."""
import argparse
import hashlib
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
    parser.add_argument("--source-commit", help="Compare the same checks to a previous building implementation")
    args = parser.parse_args()
    if args.source_commit and not re.fullmatch(r"[a-fA-F0-9]{7,40}", args.source_commit):
        parser.error("Expected a hexadecimal Git commit")
    env = msvc_environment(args.arch)
    output = ROOT / "Build/mta-client-building-model" / uuid4().hex
    output.mkdir(parents=True)
    result = {"arch": args.arch, "sourceCommit": args.source_commit, "success": False, "inputs": {}}
    path = Path("Client/mods/deathmatch/logic/CClientBuildingManager.cpp")
    raw = (subprocess.check_output(["git", "show", f"{args.source_commit}:{path.as_posix()}"], cwd=ROOT)
           if args.source_commit else (ROOT / path).read_bytes())
    result["inputs"][path.as_posix()] = hashlib.sha256(raw).hexdigest()
    host = Path(__file__).with_name("ClientBuildingModelTests.cpp").resolve()
    model = ROOT / "Client/sdk/game/CModelInfo.h"
    for source in (host, model, ROOT / "Client/sdk/game/CModelInfoLookup.h", Path(__file__).resolve(), host.with_name("test_lua_camera_bindings.py")):
        result["inputs"][source.relative_to(ROOT).as_posix()] = sha(source)
    try:
        with tempfile.TemporaryDirectory(dir=output) as temp:
            work = Path(temp)
            source = raw.decode("utf-8-sig").replace("\r\n","\n")
            (work / "building.inl").write_text(definition(source, "bool CClientBuildingManager::IsValidModel("))
            (work / "model-type.inl").write_text(definition(model.read_text(), "enum class eModelInfoType") + ";")
            compiler = shutil.which("cl.exe", path=env["PATH"])
            command = [compiler, "/nologo", "/W4", "/WX", "/EHsc", "/std:c++17", "/I" + str(work),
                       "/I" + str(ROOT / "Client/sdk"), str(host), "/Fe:host.exe"]
            for stage, cmd in (("compile", command), ("execute", [str(work / "host.exe")])):
                proc = subprocess.run(cmd, cwd=work, env=env, capture_output=True, timeout=90)
                (output / (stage + ".log")).write_bytes(proc.stdout + proc.stderr)
                result[stage] = proc.returncode
                if proc.returncode:
                    return 1
            result["checks"] = int(re.search(rb"Passed (\d+) building model checks", proc.stdout)[1])
            result["success"] = True
            return 0
    finally:
        receipt = output / "result.json"
        receipt.write_text(json.dumps(result, indent=2) + "\n")
        print(receipt)


if __name__ == "__main__":
    raise SystemExit(main())
