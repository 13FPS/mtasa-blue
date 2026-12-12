"""Compile Deathmatch's production model renderer queue methods over SDK-shaped fixtures."""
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
SOURCE = ROOT / "Client/mods/deathmatch/logic/CModelRenderer.cpp"
TEST = Path(__file__).with_name("CModelRendererCameraSortingTests.cpp")


def extract_method(source: str, signature: str) -> str:
    start = source.index(signature)
    end = source.index("\n}", start) + 2
    return source[start:end]


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x86", "x64"), required=True)
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("This focused runner uses the repository's Windows MSVC toolchain")

    run_id = uuid4().hex
    output = ROOT / "Build/definitive-model-renderer-camera" / f"{args.arch}-{run_id}"
    scratch_root = ROOT / "Build/tmp/model-renderer-camera"
    output.mkdir(parents=True)
    scratch_root.mkdir(parents=True, exist_ok=True)
    record = {
        "success": False,
        "architecture": args.arch,
        "platform": platform.platform(),
        "sourceHashes": {},
        "scope": "Actual CModelRenderer EnqueueModel, Update, and NotifyFrameEnd bodies; SDK camera matrix success, null, throw, non-finite, recovery, draw ordering, and frame cleanup.",
        "nativeGameCodeExecuted": False,
        "gameLaunched": False,
    }
    scratch = None
    try:
        production = SOURCE.read_text(encoding="utf-8-sig")
        if "0xB76870" in extract_method(production, "void CModelRenderer::Update("):
            raise ValueError("CModelRenderer::Update still contains the Classic camera address")
        methods = "\n\n".join(
            extract_method(production, signature)
            for signature in (
                "bool CModelRenderer::EnqueueModel(",
                "void CModelRenderer::Update(",
                "void CModelRenderer::NotifyFrameEnd(",
            )
        )
        with tempfile.TemporaryDirectory(dir=scratch_root) as temporary:
            scratch = Path(temporary)
            record["scratchDirectory"] = str(scratch)
            (scratch / "CModelRendererMethods.inl").write_text(methods, encoding="utf-8")
            for path in (SOURCE, ROOT / "Client/mods/deathmatch/logic/CModelRenderer.h", TEST, Path(__file__)):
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
            include_dirs = (
                scratch,
                ROOT / "Client/mods/deathmatch/logic",
                ROOT / "Shared/sdk",
                ROOT / "Shared",
            )
            include_flags = " ".join(f'/I"{path}"' for path in include_dirs)
            batch = scratch / "build.cmd"
            batch.write_text(
                "@echo off\n"
                f'call "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch={args.arch} -host_arch=x64\n'
                "if errorlevel 1 exit /b 1\n"
                f'cl /nologo /std:c++20 /EHsc {include_flags} "{TEST}" /Fe:"{scratch / "model-renderer-test.exe"}"\n',
                encoding="utf-8",
            )
            environment = dict(os.environ)
            environment.pop("CL", None)
            environment.pop("_CL_", None)
            environment["TMP"] = str(scratch)
            environment["TEMP"] = str(scratch)
            environment["TMPDIR"] = str(scratch)

            with (output / "compile.log").open("wb") as log:
                compile_result = subprocess.run(
                    [os.environ["COMSPEC"], "/d", "/c", str(batch)],
                    cwd=scratch,
                    env=environment,
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    timeout=120,
                )
            record["compileExitCode"] = compile_result.returncode
            if compile_result.returncode:
                return 1

            executable = scratch / "model-renderer-test.exe"
            record["executableSha256"] = sha256(executable)
            with (output / "execute.log").open("wb") as log:
                execute_result = subprocess.run(
                    [str(executable)],
                    cwd=scratch,
                    env=environment,
                    stdout=log,
                    stderr=subprocess.STDOUT,
                    timeout=120,
                )
            record["executeExitCode"] = execute_result.returncode
            record["success"] = execute_result.returncode == 0
            return int(not record["success"])
    finally:
        record["scratchRemoved"] = scratch is not None and not scratch.exists()
        (output / "result.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
        print(output / "result.json")


if __name__ == "__main__":
    raise SystemExit(main())
