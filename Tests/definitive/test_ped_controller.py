"""Run Deathmatch ped input and vehicle-entry paths with replaceable pad receivers."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from uuid import uuid4

ROOT = Path(__file__).resolve().parents[2]
LOGIC = "Client/mods/deathmatch/logic/"
CASES = ("missing-current", "missing-previous", "missing-set", "late", "replacement", "set", "vehicle-filters", "remote",
         "standard-pulse", "alternate-pulse", "missing-standard", "missing-alternate", "swap-standard", "swap-alternate",
         "refused-current", "refused-previous", "swapped-read", "refused-history", "swapped-history", "refused-current-write", "refused-pulse",
         "vehicle-held-gap", "vehicle-session-edge", "vehicle-aim", "vehicle-player-transfer", "vehicle-late-pad")


def method(source, name):
    declaration = re.search(r"^[^\n]+? " + re.escape(name) + r"\([^\n]*?\)(?: noexcept)?\n\{", source, re.MULTILINE)
    if not declaration:
        raise ValueError(f"Missing function {name}")
    return source[declaration.start():source.index("\n}", declaration.end()) + 2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), default="x64")
    parser.add_argument("--source-commit")
    args = parser.parse_args()
    commit = args.source_commit
    if commit and not re.fullmatch(r"[0-9a-fA-F]{7,40}", commit):
        parser.error("Expected a hexadecimal commit ID")
    output = ROOT / "Build/mta-ped-controller" / uuid4().hex
    scratch = ROOT / "Build/tmp/ped-controller"
    output.mkdir(parents=True)
    scratch.mkdir(parents=True, exist_ok=True)
    receipt = {"target": args.arch if os.name == "nt" else "host", "sourceCommit": commit, "sourceHashes": {}, "scenarios": {}}

    def source(path, historical=True):
        data = (subprocess.check_output(["git", "show", f"{commit}:{path}"], cwd=ROOT) if commit and historical else (ROOT / path).read_bytes())
        receipt["sourceHashes"][path] = hashlib.sha256(data).hexdigest()
        return data.decode("utf-8-sig").replace("\r\n", "\n")

    with tempfile.TemporaryDirectory(dir=scratch) as temp:
        work = Path(temp)
        def write(name, data):
            (work / name).write_text(data, encoding="utf-8")
        source(Path(__file__).relative_to(ROOT).as_posix(), historical=False)
        for file in ("PedControllerTests.cpp", "VehicleEntryInputTests.inl"):
            write(file, source("Tests/definitive/" + file, historical=False))
        write("CControllerState.h", source("Shared/sdk/CControllerState.h"))
        write("CClientPad.h", source(LOGIC + "CClientPad.h"))
        pad = source(LOGIC + "CClientPad.cpp")
        write("PadAccess.generated.inl", "\n".join(method(pad, "CClientPad::" + name) for name in
              ("GetLocalPad", "ReadLocalState", "WriteLocalState") if f"CClientPad::{name}(" in pad))
        ped = source(LOGIC + "CClientPed.cpp")
        header = source(LOGIC + "CClientPed.h")
        write("PadMember.generated.inl", "\n".join(line for line in header.splitlines() if re.search(r"\bm_pPad;", line)))
        init = method(ped, "CClientPed::Init")
        write("PadInit.generated.inl", "\n".join(line for line in init.splitlines() if re.search(r"\bm_pPad\s*=", line)))
        parts = [method(ped, "CClientPed::" + name) for name in
                 ("GetControllerState", "GetLastControllerState", "SetControllerState", "ReadControllerState", "PulseControllerState")
                 if f"CClientPed::{name}(" in ped]
        # Include the actual pulse ordering, both input sections and the next
        # independent frozen-ped operation. Omit unrelated streaming/physics.
        pulse = method(ped, "CClientPed::StreamedInPulse")
        prefix = pulse[:pulse.index("    // Re-create ped")]
        state_start = pulse.index("\n        }\n\n", pulse.index("        // Run any gang driveby abort")) + len("\n        }\n\n")
        section = pulse[state_start:pulse.index("        // Is our health locked?")]
        entry = pulse[pulse.index("    // Grab some vars here"):pulse.index("        // If it's local entity")]
        parts.append(prefix + entry + section + "    }\n}")
        write("PedInput.generated.inl", "\n\n".join(parts))
        game_header = source(LOGIC + "CClientGame.h")
        write("VehicleEdgeMember.generated.inl", "\n".join(line for line in game_header.splitlines() if "m_vehicleEnterKeyDown" in line))
        write("VehicleEntry.generated.inl", method(source(LOGIC + "CClientGame.cpp"), "CClientGame::DoVehicleInKeyCheck"))
        env = dict(os.environ, TEMP=temp, TMP=temp, TMPDIR=temp)
        for key in ("CL", "_CL_"):
            env.pop(key, None)
        if os.name == "nt":
            vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
            vs = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
                                          "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
            write("build.cmd", f'@echo off\ncall "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch={args.arch} -host_arch=x64\n'
                  'if errorlevel 1 exit /b 1\ncl /nologo /std:c++17 /EHsc PedControllerTests.cpp /Fe:ped.exe\n')
            compiler, executable = [os.environ["COMSPEC"], "/d", "/c", "build.cmd"], work / "ped.exe"
        else:
            compiler, executable = ["c++", "-std=c++17", "PedControllerTests.cpp", "-o", "ped"], work / "ped"
        def run(label, command):
            with (output / (label + ".log")).open("wb") as stream:
                return subprocess.run(command, cwd=work, env=env, stdout=stream, stderr=subprocess.STDOUT, timeout=120).returncode
        receipt["compile"] = run("compile", compiler)
        if receipt["compile"] == 0:
            receipt["scenarios"] = {name: run(name, [executable, name]) for name in CASES}
    receipt["success"] = receipt["compile"] == 0 and not any(receipt["scenarios"].values())
    path = output / "result.json"
    path.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(path)
    return 0 if receipt["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
