"""Compile local-player health and respawn methods against controlled SDK fakes."""

import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[2]
LOGIC = ROOT / "Client/mods/deathmatch/logic"
FIXTURE = Path(__file__).with_name("LocalPlayerRespawnTests.cpp")
METHOD_NAMES = ("SetHealth", "InternalSetHealth", "Respawn")
SCENARIOS = (
    "live health without respawn",
    "zero health local revival with vehicle and camera restoration",
    "pre-stream health cache and locked health",
    "refused local revival does not publish cache",
    "remote recreation and Classic local respawn behavior",
    "lease withdrawal during native GetHealth",
    "lease withdrawal during native Respawn",
    "lease withdrawal during client SetPosition",
    "lease withdrawal during native SetHealth",
    "lease withdrawal during state restore GetHealth",
    "full state restoration",
    "borrowed and implicit positions survive callbacks and a mutable SDK argument",
    "runtime_error refusal in each extracted method",
)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def balanced_brace(source, opening):
    depth = 0
    index = opening
    state = "code"
    while index < len(source):
        char = source[index]
        next_char = source[index + 1] if index + 1 < len(source) else ""
        if state == "line-comment":
            if char == "\n":
                state = "code"
        elif state == "block-comment":
            if char == "*" and next_char == "/":
                state = "code"
                index += 1
        elif state in ("string", "character"):
            if char == "\\":
                index += 1
            elif (state == "string" and char == '"') or (state == "character" and char == "'"):
                state = "code"
        elif char == "/" and next_char == "/":
            state = "line-comment"
            index += 1
        elif char == "/" and next_char == "*":
            state = "block-comment"
            index += 1
        elif char == '"':
            state = "string"
        elif char == "'":
            state = "character"
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return index
        index += 1
    raise ValueError("unbalanced C++ braces while extracting method")


def extract_struct(source):
    match = re.search(r"^struct CClientPed::HealthOperation\b", source, re.MULTILINE)
    if not match:
        raise ValueError("Missing CClientPed::HealthOperation")
    opening = source.index("{", match.end())
    closing = balanced_brace(source, opening)
    semicolon = source.index(";", closing + 1)
    return source[match.start() : semicolon + 1]


def extract_method(source, name):
    match = re.search(rf"^bool CClientPed::{re.escape(name)}\(", source, re.MULTILINE)
    if not match:
        raise ValueError(f"Missing CClientPed::{name}")
    opening = source.index("{", match.end())
    closing = balanced_brace(source, opening)
    end = closing + 1
    cursor = end
    while cursor < len(source) and source[cursor].isspace():
        cursor += 1
    catch_count = 0
    while source.startswith("catch", cursor):
        catch_opening = source.index("{", cursor)
        catch_closing = balanced_brace(source, catch_opening)
        end = catch_closing + 1
        cursor = end
        while cursor < len(source) and source[cursor].isspace():
            cursor += 1
        catch_count += 1
    if catch_count != 1 or "catch (const std::runtime_error&)" not in source[closing + 1 : end]:
        raise ValueError(f"CClientPed::{name} must include its runtime_error catch handler")
    return source[match.start() : end]


def locate_developer_command():
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    install = subprocess.check_output(
        [
            vswhere,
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
    developer = Path(install) / "Common7/Tools/VsDevCmd.bat"
    if not developer.is_file():
        raise FileNotFoundError(developer)
    return developer


def main():
    source_path = LOGIC / "CClientPed.cpp"
    header_path = LOGIC / "CClientPed.h"
    source_bytes = source_path.read_bytes()
    header_bytes = header_path.read_bytes()
    source = source_bytes.decode("utf-8-sig").replace("\r\n", "\n")
    methods = {name: extract_method(source, name) for name in METHOD_NAMES}
    operation = extract_struct(source)
    production = "\n\n".join([operation, *(methods[name] for name in METHOD_NAMES)])

    output = ROOT / "Build/definitive-recovery/local-player-respawn" / uuid4().hex
    output.mkdir(parents=True)
    scratch = ROOT / "Build/tmp/local-player-respawn"
    scratch.mkdir(parents=True, exist_ok=True)
    receipt = {
        "platform": os.name,
        "targetArchitectures": ["x64", "x86"],
        "sourceHashes": {
            source_path.relative_to(ROOT).as_posix(): sha256(source_bytes),
            header_path.relative_to(ROOT).as_posix(): sha256(header_bytes),
            FIXTURE.relative_to(ROOT).as_posix(): sha256(FIXTURE.read_bytes()),
            Path(__file__).resolve().relative_to(ROOT).as_posix(): sha256(Path(__file__).read_bytes()),
        },
        "extractedMethods": ["CClientPed::HealthOperation", *METHOD_NAMES],
        "extractedMethodHashes": {"CClientPed::HealthOperation": sha256(operation.encode("utf-8")), **{name: sha256(body.encode("utf-8")) for name, body in methods.items()}},
        "catchBlocksIncluded": {name: "catch (const std::runtime_error&)" in body for name, body in methods.items()},
        "scenarios": list(SCENARIOS),
        "architectures": {},
    }

    with tempfile.TemporaryDirectory(dir=scratch) as temporary:
        work = Path(temporary)
        (work / FIXTURE.name).write_bytes(FIXTURE.read_bytes())
        (work / "LocalPlayerRespawnMethods.generated.inl").write_text(production, encoding="utf-8")
        environment = dict(os.environ, TMP=temporary, TEMP=temporary, TMPDIR=temporary)
        for key in ("CL", "_CL_"):
            environment.pop(key, None)
        developer = locate_developer_command()
        for arch in ("x64", "x86"):
            command = work / f"build-{arch}.cmd"
            executable = work / f"respawn-{arch}.exe"
            command.write_text(
                f'@echo off\ncall "{developer}" -no_logo -arch={arch} -host_arch=x64\n'
                f"if errorlevel 1 exit /b 1\n"
                f'cl /nologo /EHsc /std:c++17 "{FIXTURE.name}" /Fe:"{executable.name}"\n'
                f"if errorlevel 1 exit /b 1\n"
                f'"{executable}"\nexit /b %errorlevel%\n',
                encoding="utf-8",
            )
            completed = subprocess.run(
                [environment["COMSPEC"], "/d", "/c", command.name],
                cwd=work,
                env=environment,
                capture_output=True,
                text=True,
                timeout=120,
            )
            output_text = completed.stdout + completed.stderr
            checks = None
            for line in output_text.splitlines():
                if line.startswith("checksPassed="):
                    checks = int(line.partition("=")[2])
            receipt["architectures"][arch] = {
                "exitCode": completed.returncode,
                "checksPassed": checks,
                "passed": completed.returncode == 0 and checks is not None,
                "output": output_text[-8000:],
            }
            (output / f"{arch}.log").write_text(output_text, encoding="utf-8")

    receipt["successfulChecks"] = sum(result["checksPassed"] or 0 for result in receipt["architectures"].values())
    receipt["success"] = all(result["passed"] for result in receipt["architectures"].values())
    result_path = output / "result.json"
    result_path.write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(result_path)
    print(json.dumps(receipt, indent=2))
    return 0 if receipt["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
