"""Run focused CPools usage SDK and CMemStats row checks with MSVC."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import tempfile
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[2]
POOL_HEADER = ROOT / "Client/sdk/game/CPools.h"
MEMSTATS = ROOT / "Client/core/CMemStats.cpp"
TEST = Path(__file__).with_name("PoolUsageQueryTests.cpp")


def unused_pool_methods(header: str) -> tuple[str, int]:
    without_comments = re.sub(r"/\*[\s\S]*?\*/|//[^\n]*", "", header)
    declarations = re.findall(r"\bvirtual\s+([\s\S]*?)\s*=\s*0\s*;", without_comments)
    lines = []
    skip = {"GetPoolCapacity", "GetNumberOfUsedSpaces"}
    for raw in declarations:
        declaration = " ".join(raw.split())
        names = re.findall(r"([A-Za-z_]\w*)\s*\(", declaration)
        if not names:
            raise ValueError(f"Could not parse CPools pure virtual declaration: {declaration}")
        name = names[-1]
        if name in skip:
            continue
        open_paren = declaration.index("(", declaration.rfind(name))
        close_paren = declaration.rfind(")")
        if close_paren < open_paren:
            raise ValueError(f"Unbalanced CPools declaration: {declaration}")
        arguments = declaration[open_paren + 1 : close_paren]
        parsed_arguments = []
        for argument in arguments.split(",") if arguments.strip() else []:
            parsed_arguments.append(argument.split("=", 1)[0].strip())
        signature = declaration[:open_paren] + "(" + ", ".join(parsed_arguments) + ")" + declaration[close_paren + 1 :]
        lines.append(signature + " override { std::abort(); }")
    if len(declarations) < 30:
        raise ValueError("CPools interface unexpectedly has too few pure virtual methods")
    return "\n".join(lines), len(declarations)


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
    raise ValueError("Could not find the matching end of the CMemStats pool loop")


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("This focused runner uses the repository's Windows MSVC toolchain")

    run_id = uuid4().hex
    output = ROOT / "Build/definitive-pool-usage-query" / f"{args.arch}-{run_id}"
    scratch_root = ROOT / "Build/tmp/pool-usage-query"
    output.mkdir(parents=True)
    scratch_root.mkdir(parents=True, exist_ok=True)
    record = {
        "success": False,
        "architecture": args.arch,
        "platform": platform.platform(),
        "sourceHashes": {},
        "scope": "Actual CPools interface with combined CPoolUsageQuery dispatch, malformed/unavailable cases, Classic split-getter fallback, and the actual CMemStats pool row loop at high counts.",
        "nativeGameCodeExecuted": False,
        "gameLaunched": False,
    }
    scratch = None
    try:
        header = POOL_HEADER.read_text(encoding="utf-8-sig")
        memstats = MEMSTATS.read_text(encoding="utf-8-sig")
        unused, pure_virtual_count = unused_pool_methods(header)
        rows = extract_cpp_block(memstats, "for (int i = 0; i < MAX_POOLS; i++)")
        markup = extract_cpp_block(memstats, "if (const char* szPos = strchr(szText, '~'))")
        if "static_cast<std::int64_t>(usage->used) * 100 / usage->capacity" not in rows or "|N/A|N/A|N/A" not in rows:
            raise ValueError("CMemStats pool row logic changed; review its focused fixture")
        if "szPos[1] && szPos[2] == '0'" not in markup or "strTemp.erase(iPos, 2)" not in markup:
            raise ValueError("CMemStats markup logic changed; review its focused fixture")
        with tempfile.TemporaryDirectory(dir=scratch_root) as temporary:
            scratch = Path(temporary)
            record["scratchDirectory"] = str(scratch)
            (scratch / "UnusedPools.inl").write_text(unused, encoding="utf-8")
            (scratch / "PoolUsageRows.inl").write_text(
                "void AppendProductionPoolRows(CDxTable& table)\n{\n" + rows + "\n}\n", encoding="utf-8"
            )
            (scratch / "PoolUsageMarkup.inl").write_text(markup, encoding="utf-8")
            for path in (POOL_HEADER, ROOT / "Client/sdk/game/CPoolUsage.h", MEMSTATS, TEST, Path(__file__)):
                record["sourceHashes"][str(path.relative_to(ROOT)).replace("\\", "/")] = sha256(path)
            record["cpoolsPureVirtualCount"] = pure_virtual_count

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
            include_dirs = (scratch, ROOT / "Client/sdk", ROOT / "Shared/sdk", ROOT / "Shared")
            include_flags = " ".join(f'/I"{path}"' for path in include_dirs)
            executable = scratch / "pool-usage-query-test.exe"
            batch = scratch / "build.cmd"
            batch.write_text(
                "@echo off\n"
                f'call "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch={args.arch} -host_arch=x64\n'
                "if errorlevel 1 exit /b 1\n"
                f'cl /nologo /std:c++20 /EHsc {include_flags} "{TEST}" /Fe:"{executable}"\n',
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
