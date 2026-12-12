"""Compile Deathmatch's real spawn methods against small in-process fakes."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[2]
LOGIC = ROOT / "Client/mods/deathmatch/logic"
CASES = (
    "spawn-packet-success-local",
    "spawn-packet-success-remote",
    "spawn-packet-success-classic",
    "spawn-packet-refused-skin",
    "spawn-packet-refused-health",
    "spawn-packet-missing-motion",
    "spawn-packet-refused-motion",
    "spawn-packet-withdrawn-during-motion",
    "spawn-packet-init-failure",
    "spawn-packet-withdrawn-during-model",
    "spawn-packet-replaced-during-sync",
    "spawn-packet-stale-team",
    "spawn-packet-model-throws",
    "spawn-packet-sdk-throws",
    "spawn-packet-queued-skin",
    "spawn-packet-queued-skin-refused",
    "spawn-packet-remote-replaced",
    "spawn-packet-changed-actor",
    "spawn-packet-lost-skin",
    "spawn-packet-empty-clump",
    "spawn-packet-repaired-clump",
    "spawn-packet-lost-clump",
    "spawn-packet-skin-changed-during-clump",
    "spawn-packet-lost-clump-during-sync",
    "spawn-packet-lost-skin-during-sync",
)


def method(source, owner, name):
    import re

    match = re.search(rf"^(?:void|bool) {owner}::{name}\(", source, re.MULTILINE)
    if not match:
        raise ValueError(f"Missing {owner}::{name}")
    return source[match.start() : source.index("\n}", match.start()) + 2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), help="Target MSVC architecture (default: x64)")
    args = parser.parse_args()
    if args.arch and os.name != "nt":
        parser.error("--arch selects an MSVC target on Windows")
    arch = args.arch or ("x64" if os.name == "nt" else platform.machine())
    output = ROOT / "Build/definitive-recovery/local-player-spawn" / uuid4().hex
    output.mkdir(parents=True)
    runner = Path(__file__)
    fixture = ROOT / "Tests/definitive/LocalPlayerSpawnTests.cpp"
    header = fixture.with_name("LocalPlayerSpawnFixture.h")
    source_files = (LOGIC / "CClientPed.cpp", LOGIC / "CPacketHandler.cpp")
    receipt = {
        "platform": platform.system(),
        "target": arch,
        "machine": platform.machine(),
        "sourceHashes": {runner.name: hashlib.sha256(runner.read_bytes()).hexdigest()},
        "scenarios": {},
    }
    sources = []
    for path in source_files:
        data = path.read_bytes()
        receipt["sourceHashes"][path.relative_to(ROOT).as_posix()] = hashlib.sha256(data).hexdigest()
        sources.append(data.decode("utf-8-sig").replace("\r\n", "\n"))
    receipt["sourceHashes"][fixture.relative_to(ROOT).as_posix()] = hashlib.sha256(fixture.read_bytes()).hexdigest()
    receipt["sourceHashes"][header.relative_to(ROOT).as_posix()] = hashlib.sha256(header.read_bytes()).hexdigest()
    production = "\n\n".join((method(sources[0], "CClientPed", "Spawn"), method(sources[1], "CPacketHandler", "Packet_PlayerSpawn")))

    scratch = ROOT / "Build/tmp/local-player-spawn"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as temporary:
        work = Path(temporary)
        shutil.copyfile(fixture, work / fixture.name)
        shutil.copyfile(header, work / header.name)
        skin = LOGIC / "CLocalPlayerSkin.h"
        receipt["sourceHashes"][skin.relative_to(ROOT).as_posix()] = hashlib.sha256(skin.read_bytes()).hexdigest()
        shutil.copyfile(skin, work / skin.name)
        observation = ROOT / "Client/sdk/game/CLocalPlayerSkinObservation.h"
        receipt["sourceHashes"][observation.relative_to(ROOT).as_posix()] = hashlib.sha256(observation.read_bytes()).hexdigest()
        (work / "game").mkdir()
        shutil.copyfile(observation, work / "game" / observation.name)
        motion = ROOT / "Client/sdk/game/CLocalPlayerSpawnMotion.h"
        receipt["sourceHashes"][motion.relative_to(ROOT).as_posix()] = hashlib.sha256(motion.read_bytes()).hexdigest()
        shutil.copyfile(motion, work / motion.name)
        (work / "LocalPlayerSpawnMethods.generated.inl").write_text(production, encoding="utf-8")
        env = dict(os.environ, TMP=temporary, TEMP=temporary, TMPDIR=temporary)
        for key in ("CL", "_CL_"):
            env.pop(key, None)
        if os.name == "nt":
            vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
            vs = subprocess.check_output(
                [vswhere, "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"],
                text=True,
            ).strip()
            developer = Path(vs) / "Common7/Tools/VsDevCmd.bat"
            (work / "build.cmd").write_text(
                f'@echo off\ncall "{developer}" -no_logo -arch={arch} -host_arch=x64\n'
                f"if errorlevel 1 exit /b 1\ncl /nologo /std:c++17 /EHsc {fixture.name} /Fe:spawn.exe\n",
                encoding="utf-8",
            )
            build = [os.environ["COMSPEC"], "/d", "/c", "build.cmd"]
            executable = work / "spawn.exe"
        else:
            executable = work / "spawn"
            build = ["c++", "-std=c++17", fixture.name, "-o", str(executable)]

        with (output / "compile.log").open("wb") as log:
            receipt["compile"] = subprocess.run(build, cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=120).returncode
        if receipt["compile"] == 0:
            for case in CASES:
                with (output / f"{case}.log").open("wb") as log:
                    receipt["scenarios"][case] = subprocess.run(
                        [executable, case], cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=120
                    ).returncode
    receipt["success"] = receipt["compile"] == 0 and all(code == 0 for code in receipt["scenarios"].values())
    result = output / "result.json"
    result.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(result)
    return 0 if receipt["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
