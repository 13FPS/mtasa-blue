"""Exercise the production client camera focus, streaming notifications and Lua target lookup."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from uuid import uuid4

from test_lua_camera_bindings import ROOT, definition, msvc_environment

HOST = Path(__file__).with_name("ClientCameraFocusTests.cpp")
LOGIC = "Client/mods/deathmatch/logic/"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x64", "x86"), default="x64")
    parser.add_argument("--source-commit")
    args = parser.parse_args()
    if args.source_commit and not re.fullmatch(r"[a-fA-F0-9]{7,40}", args.source_commit):
        parser.error("Expected a hexadecimal commit ID")
    out = ROOT / "Build/definitive-recovery/client-camera-focus" / uuid4().hex
    scratch = ROOT / "Build/tmp/client-camera-focus"
    out.mkdir(parents=True)
    scratch.mkdir(parents=True, exist_ok=True)
    record = {"arch": args.arch, "sourceCommit": args.source_commit, "success": False, "inputs": {}}

    def source(path):
        data = (subprocess.check_output(["git", "show", f"{args.source_commit}:{path}"], cwd=ROOT)
                if args.source_commit else (ROOT / path).read_bytes())
        record["inputs"][path] = hashlib.sha256(data).hexdigest()
        return data.decode("utf-8-sig").replace("\r\n", "\n")

    camera = source(LOGIC + "CClientCamera.cpp")
    camera_header = source(LOGIC + "CClientCamera.h")
    functions = source(LOGIC + "CStaticFunctionDefinitions.cpp")
    rpc = source(LOGIC + "rpc/CCameraRPCs.cpp")
    lua = source(LOGIC + "luadefs/CLuaCameraDefs.cpp")
    signatures = ["void CClientCamera::" + name for name in (
        "SetFocus(CClientEntity*", "SetFocus(CClientPlayer*", "SetFocus(CVector*", "SetFocusToLocalPlayer()", "SetFocusToLocalPlayerImpl()",
        "Reset()", "InvalidateEntity(", "RestoreEntity(", "UnreferenceEntity(", "UnreferencePlayer(", "DoPulse()")]
    signatures += ["CClientEntity* CClientCamera::GetTargetEntity()"]
    orbit_return = "bool" if "bool CClientCamera::SetOrbitTarget(" in camera else "void"
    signatures.append(orbit_return + " CClientCamera::SetOrbitTarget(")
    toggle_return = "bool" if "bool CClientCamera::ToggleCameraFixedMode(" in camera else "void"
    signatures.append(toggle_return + " CClientCamera::ToggleCameraFixedMode(")
    for name in ("void CClientCamera::SetEntityFocus(", "void CClientCamera::ReleaseFocusTarget()", "CClientEntity* CClientCamera::GetTargetEntity(CCam*"):
        if name in camera:
            signatures.append(name)
    bodies = [definition(camera, name) for name in signatures]
    bodies += [definition(rpc, "void CCameraRPCs::SetCameraMatrix("), definition(functions, "bool CStaticFunctionDefinitions::SetCameraMatrix("),
               definition(functions, "bool CStaticFunctionDefinitions::SetCameraTarget(const CVector&"),
               definition(functions, "bool CStaticFunctionDefinitions::SetCameraTarget(CClientEntity*"),
               definition(functions, "CClientEntity* CStaticFunctionDefinitions::GetCameraTarget()"),
               definition(lua, "std::variant<CClientEntity*, bool> CLuaCameraDefs::GetCameraTarget()")]
    for path in (Path(__file__), HOST, Path(__file__).with_name("test_lua_camera_bindings.py")):
        record["inputs"][path.name] = hashlib.sha256(path.read_bytes()).hexdigest()
    try:
        with tempfile.TemporaryDirectory(dir=scratch) as temp:
            work = Path(temp)
            declarations = [line.strip() for line in camera_header.splitlines() if "SetOrbitTarget(" in line or "HasGameCamera() const" in line or "ToggleCameraFixedMode(" in line]
            (work / "CameraFocusDeclarations.inl").write_text("\n".join(declarations))
            (work / "CameraFocus.inl").write_text("\n".join(bodies), encoding="utf-8")
            env = dict(msvc_environment(args.arch), TMP=temp, TEMP=temp)
            compile_cmd = [shutil.which("cl.exe", path=env["PATH"]), "/nologo", "/W4", "/WX", "/std:c++20", "/EHsc", f"/I{work}", f"/I{ROOT / 'Shared/sdk'}", str(HOST), "/Fe:test.exe"]
            # The historical source has an implicit double-to-float heading conversion.
            compile_cmd.insert(3, "/wd4244")
            for phase, cmd in (("compile", compile_cmd), ("execute", [str(work / "test.exe")])):
                with (out / f"{phase}.log").open("wb") as stream:
                    record[phase] = subprocess.run(cmd, cwd=work, env=env, stdout=stream, stderr=subprocess.STDOUT, timeout=90).returncode
                if record[phase]:
                    break
            if "execute" in record:
                lines = (out / "execute.log").read_text().splitlines()
                record["cases"] = {m[2]: m[1] == "PASS" for line in lines if (m := re.match(r"^(PASS|FAIL) (.+?)(?: --|$)", line))}
                record["success"] = record["execute"] == 0 and len(record["cases"]) == 20 and all(record["cases"].values())
    finally:
        receipt = out / "result.json"
        receipt.write_text(json.dumps(record, indent=2) + "\n")
        print(receipt)
    return int(not record["success"])


if __name__ == "__main__":
    raise SystemExit(main())
