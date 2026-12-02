"""Replay real local recording files with controlled pad, vehicle and in-memory packet receivers."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from uuid import uuid4

from test_lua_camera_bindings import definition, msvc_environment, sha


ROOT = Path(__file__).resolve().parents[2]
HOST = Path(__file__).with_name("PacketRecorderPadTests.cpp")
LOGIC = "Client/mods/deathmatch/logic/"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    args = parser.parse_args()
    out = ROOT / "Build/mta-packet-recorder-pad" / uuid4().hex
    out.mkdir(parents=True)
    record = {"success": False, "architecture": args.arch, "inputs": {}, "gameStarted": False, "networkStarted": False}

    def source(path):
        record["inputs"][path] = sha(ROOT / path)
        return (ROOT / path).read_text(encoding="utf-8-sig")

    try:
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            work = Path(tmp)
            for name in ("StdInc.h", "CClientManager.h"):
                (work / name).write_text("// The host supplies the owner services.\n")
            for name in ("CClientPacketRecorder.h", "CClientPacketRecorder.cpp"):
                (work / name).write_text(source(LOGIC + name))
            pad = source(LOGIC + "CClientPad.cpp")
            (work / "PadCalls.inl").write_text("\n".join(definition(pad, result + " CClientPad::" + fn + "(") for result, fn in (
                ("CPad*", "GetLocalPad"), ("CPad*", "ReadLocalState"), ("bool", "WriteLocalState"))))
            network = source(LOGIC + "CNetAPI.cpp")
            (work / "NetworkTrouble.inl").write_text(definition(network, "if (!g_pClientGame->IsDownloadingBigPacket() && (m_bStoredReturnSync)"))
            for path in (HOST, Path(__file__), Path(__file__).with_name("test_lua_camera_bindings.py")):
                source(path.relative_to(ROOT).as_posix())
            for path in ("Shared/sdk/CControllerState.h", "Client/sdk/game/CPad.h", "Shared/sdk/CMatrix.h", "Shared/sdk/CVector.h"):
                source(path)
            env = msvc_environment(args.arch)
            env.update(TEMP=tmp, TMP=tmp)
            compile_cmd = [shutil.which("cl.exe", path=env["PATH"]), "/nologo", "/std:c++20", "/EHsc", "/O2", "/DNOMINMAX",
                           "/D_CRT_SECURE_NO_WARNINGS", "/I" + tmp, "/I" + str(ROOT / "Shared/sdk"), "/I" + str(ROOT / "Client/sdk"),
                           str(HOST), "/Fetest.exe"]
            for phase, cmd in (("compile", compile_cmd), ("execute", [work / "test.exe"])):
                proc = subprocess.run(cmd, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
                (out / (phase + ".log")).write_bytes(proc.stdout)
                record[phase] = proc.returncode
                if proc.returncode:
                    break
            record["success"] = record.get("execute") == 0
            if any(sha(ROOT / path) != digest for path, digest in record["inputs"].items()):
                raise ValueError("Recorder inputs changed while testing")
    finally:
        receipt = out / "result.json"
        receipt.write_text(json.dumps(record, indent=2) + "\n")
        print(receipt)
    return int(not record["success"])


if __name__ == "__main__":
    raise SystemExit(main())
