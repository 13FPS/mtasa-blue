"""Run the Core key-bind frame entry points through startup and pad replacement."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from uuid import uuid4

from test_lua_camera_bindings import ROOT, definition, msvc_environment, sha


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    arch = parser.parse_args().arch
    out = ROOT / "Build/definitive-recovery" / ("core-pad-frames-" + uuid4().hex)
    out.mkdir(parents=True)
    scratch = ROOT / "Build/tmp"
    scratch.mkdir(exist_ok=True)
    binds = ROOT / "Client/core/CKeyBinds.cpp"
    pad = ROOT / "Client/core/GamePad.h"
    joystick = ROOT / "Client/core/CJoystickManager.cpp"
    host = Path(__file__).with_name("CorePadFrameTests.cpp")
    local_pool = ROOT / "Client/sdk/game/CLocalPlayerPool.h"
    inputs = [binds, pad, joystick, local_pool, host, Path(__file__), ROOT / "Shared/sdk/CControlStateSynthesis.h", ROOT / "Shared/sdk/CControllerState.h",
              ROOT / "Shared/sdk/CControllerActions.h", ROOT / "Shared/sdk/enums/SystemState.h", ROOT / "Shared/sdk/CPadFeedbackPolicy.h"]
    record = {"architecture": arch, "inputs": {p.relative_to(ROOT).as_posix(): sha(p) for p in inputs}, "success": False}
    try:
        with tempfile.TemporaryDirectory(dir=scratch) as tmp:
            work = Path(tmp)
            shutil.copyfile(local_pool, work / local_pool.name)
            (work / "CPools.h").write_text("#pragma once\n")
            source = binds.read_text(encoding="utf-8-sig")
            methods = ("void CKeyBinds::DoPreFramePulse(", "void CKeyBinds::DoPostFramePulse(")
            bodies = [definition(pad.read_text(), "inline CPad* GetCurrentPad("), *(definition(source, method) for method in methods)]
            (work / "CorePadPulses.inl").write_text("\n".join(bodies))
            vibration = joystick.read_text(encoding="utf-8-sig")
            methods = ("bool CJoystickManager::SyncGtaVibrationPref(", "WORD CJoystickManager::GetVibrationSpeed(", "void CJoystickManager::ApplyVibration(")
            (work / "CoreVibration.inl").write_text("\n".join(definition(vibration, method) for method in methods))
            env = msvc_environment(arch)
            env.update(TEMP=tmp, TMP=tmp)
            compiler = shutil.which("cl.exe", path=env["PATH"])
            command = [compiler, "/nologo", "/std:c++20", "/EHsc", "/O2", "/DNOMINMAX", "/I" + tmp, "/I" + str(ROOT / "Shared/sdk"),
                       str(host), "user32.lib", "/Fe:frames.exe"]
            for name, args in (("compile", command), ("run", [work / "frames.exe"])):
                result = subprocess.run(args, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
                (out / (name + ".log")).write_bytes(result.stdout)
                result.check_returncode()
            record["success"] = all(sha(ROOT / path) == digest for path, digest in record["inputs"].items())
    finally:
        receipt = out / "result.json"
        receipt.write_text(json.dumps(record, indent=2))
        print(receipt)
    return int(not record["success"])


if __name__ == "__main__":
    raise SystemExit(main())
