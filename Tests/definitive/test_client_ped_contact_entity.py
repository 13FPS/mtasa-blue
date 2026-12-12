"""Compile and execute focused checks against CClientPed::GetContactEntity()."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "Client/mods/deathmatch/logic/CClientPed.cpp"
TEST = Path(__file__).with_name("ClientPedContactEntityTests.cpp")
MARKER = "CClientEntity* CClientPed::GetContactEntity()"


def extract_cpp_block(source: str, marker: str) -> str:
    start = source.index(marker)
    opening = source.index("{", start)
    depth = 0
    index = opening
    state = "code"
    while index < len(source):
        current = source[index]
        following = source[index + 1] if index + 1 < len(source) else ""
        if state == "code":
            if current == "/" and following == "/":
                state = "line_comment"
                index += 2
                continue
            if current == "/" and following == "*":
                state = "block_comment"
                index += 2
                continue
            if current == '"':
                state = "string"
            elif current == "'":
                state = "character"
            elif current == "{":
                depth += 1
            elif current == "}":
                depth -= 1
                if depth == 0:
                    return source[start : index + 1]
        elif state == "line_comment":
            if current == "\n":
                state = "code"
        elif state == "block_comment":
            if current == "*" and following == "/":
                state = "code"
                index += 2
                continue
        elif state in ("string", "character"):
            if current == "\\":
                index += 2
                continue
            if (state == "string" and current == '"') or (state == "character" and current == "'"):
                state = "code"
        index += 1
    raise ValueError("Could not find the matching end of GetContactEntity")


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("This focused runner uses the repository's Windows MSVC toolchain")

    run_id = uuid4().hex
    output = ROOT / "Build/definitive-client-ped-contact-entity" / f"{args.arch}-{run_id}"
    scratch_root = ROOT / "Build/tmp/client-ped-contact-entity"
    output.mkdir(parents=True)
    scratch_root.mkdir(parents=True, exist_ok=True)
    record = {
        "success": False,
        "architecture": args.arch,
        "platform": platform.platform(),
        "sourceHashes": {},
        "nativeGameCodeExecuted": False,
        "gameLaunched": False,
        "scope": "Extracted production GetContactEntity method with null/refused SDK service fixtures; no native game or pool code executed.",
    }
    scratch = None
    try:
        source = SOURCE.read_text(encoding="utf-8-sig")
        method = extract_cpp_block(source, MARKER)

        with tempfile.TemporaryDirectory(dir=scratch_root) as temporary:
            scratch = Path(temporary)
            record["scratchDirectory"] = str(scratch)
            (scratch / "ContactEntityMethod.inl").write_text(method, encoding="utf-8")
            for path in (SOURCE, TEST, Path(__file__)):
                record["sourceHashes"][str(path.relative_to(ROOT)).replace("\\", "/")] = sha256(path)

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
            executable = scratch / "client-ped-contact-entity-test.exe"
            batch = scratch / "build.cmd"
            batch.write_text(
                "@echo off\n"
                f'call "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch={args.arch} -host_arch=x64\n'
                "if errorlevel 1 exit /b 1\n"
                f'cl /nologo /std:c++20 /EHsc /I"{scratch}" "{TEST}" /Fe:"{executable}"\n',
                encoding="utf-8",
            )
            environment = dict(os.environ)
            environment.pop("CL", None)
            environment.pop("_CL_", None)
            environment["TMP"] = str(scratch)
            environment["TEMP"] = str(scratch)
            environment["TMPDIR"] = str(scratch)
            with (output / "compile.log").open("wb") as log:
                compiled = subprocess.run(
                    [os.environ["COMSPEC"], "/d", "/c", str(batch)],
                    cwd=scratch,
                    env=environment,
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    timeout=120,
                )
            record["compileExitCode"] = compiled.returncode
            if compiled.returncode:
                return 1

            record["executableSha256"] = sha256(executable)
            with (output / "execute.log").open("wb") as log:
                executed = subprocess.run(
                    [str(executable)],
                    cwd=scratch,
                    env=environment,
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    timeout=120,
                )
            record["executeExitCode"] = executed.returncode
            record["success"] = executed.returncode == 0
            return int(not record["success"])
    finally:
        record["scratchRemoved"] = scratch is not None and not scratch.exists()
        (output / "result.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
        print(output / "result.json")


if __name__ == "__main__":
    raise SystemExit(main())
