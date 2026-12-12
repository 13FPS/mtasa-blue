"""Compile and run focused DE CPools optional-service checks with MSVC."""
import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[2]
TEST = Path(__file__).with_name("CPoolsNativeServicesDETests.cpp")
SOURCES = [
    ROOT / "Client/game_de/CPoolsDE.cpp",
    ROOT / "Client/game_de/CPoolsEntityDE.cpp",
    ROOT / "Client/game_de/CPedPooledDE.cpp",
    ROOT / "Client/game_de/CPoolsUsageDE.cpp",
    ROOT / "Client/game_de/CBuildingsPoolUsageDE.cpp",
    ROOT / "Client/game_de/CPtrNodeSingleLinkPoolUsageDE.cpp",
    ROOT / "Client/game_de/CPoolsNativeServicesDE.cpp",
    TEST,
]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x64",), required=True, help="The qualified DE native profiles require 64-bit pointers")
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("This focused runner uses the repository's Windows MSVC toolchain")

    run_id = uuid4().hex
    output = ROOT / "Build/definitive-pools-native-services-de" / f"{args.arch}-{run_id}"
    scratch_root = ROOT / "Build/tmp/pools-native-services-de"
    output.mkdir(parents=True)
    scratch_root.mkdir(parents=True, exist_ok=True)
    scratch = None
    record = {
        "success": False,
        "architecture": args.arch,
        "platform": platform.platform(),
        "scope": "DE CPools optional owner dispatch, stable nested service references, qualified usage reads, refusal, reentrancy, and generation change.",
        "nativeGameCodeExecuted": False,
        "gameLaunched": False,
    }
    try:
        program_files_x86 = Path(os.environ["ProgramFiles(x86)"])
        vswhere = program_files_x86 / "Microsoft Visual Studio/Installer/vswhere.exe"
        vs = subprocess.check_output(
            [
                str(vswhere),
                "-latest",
                "-products",
                "*",
                "-requires",
                "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                "-property",
                "installationPath",
            ],
            text=True,
        ).strip()
        includes = [ROOT / "Client/sdk", ROOT / "Shared/sdk", ROOT / "Shared"]
        include_flags = " ".join(f'/I"{path}"' for path in includes)
        source_args = " ".join(f'"{path}"' for path in SOURCES)
        executable = output / "pools-native-services-de.exe"
        scratch = scratch_root / run_id
        scratch.mkdir()
        environment = dict(os.environ)
        environment.pop("CL", None)
        environment.pop("_CL_", None)
        environment["TMP"] = str(scratch)
        environment["TEMP"] = str(scratch)
        environment["TMPDIR"] = str(scratch)
        batch = scratch / "build.cmd"
        batch.write_text(
            "@echo off\n"
            f'call "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch={args.arch} -host_arch=x64\n'
            "if errorlevel 1 exit /b 1\n"
            f'cl /nologo /std:c++20 /EHsc /DNOMINMAX {include_flags} {source_args} /Fe:"{executable}"\n'
            "if errorlevel 1 exit /b 1\n"
            f'"{executable}"\n',
            encoding="utf-8",
        )
        with (output / "run.log").open("wb") as log:
            completed = subprocess.run(
                [os.environ["COMSPEC"], "/d", "/c", str(batch)],
                cwd=scratch,
                env=environment,
                stdout=log,
                stderr=subprocess.STDOUT,
                timeout=180,
            )
        record["exitCode"] = completed.returncode
        record["success"] = completed.returncode == 0
        return int(not record["success"])
    finally:
        (output / "result.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
        if scratch is not None:
            resolved_scratch = scratch.resolve()
            if resolved_scratch.parent == scratch_root.resolve() and resolved_scratch.is_dir():
                shutil.rmtree(resolved_scratch, ignore_errors=True)
        print(output / "result.json")


if __name__ == "__main__":
    raise SystemExit(main())
