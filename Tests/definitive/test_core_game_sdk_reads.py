"""Check guarded Core game reads in DE and preserve classic exception behavior."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
from uuid import uuid4

ROOT = Path(__file__).resolve().parents[2]


def main():
    output = ROOT / "Build/mta-core-game-sdk-reads" / uuid4().hex
    output.mkdir(parents=True)
    scratch_parent = ROOT / "Build/tmp"
    scratch_parent.mkdir(parents=True, exist_ok=True)
    scratch = scratch_parent / f"core-game-sdk-reads-{uuid4().hex}"
    scratch.mkdir()
    fixture = ROOT / "Tests/definitive/CoreGameSdkReadTests.cpp"
    core = ROOT / "Client/core/CCore.cpp"
    record = {"success": False, "inputs": {}}
    try:
        for path in (fixture, core, ROOT / "Client/core/DefinitiveGameSdkRead.h"):
            record["inputs"][path.relative_to(ROOT).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()

        source = core.read_text(encoding="utf-8-sig")
        checks = {
            "menu_ready_condition_guards_net_pointer": "m_menuFrame >= 5 && !m_isNetworkReady && m_pNet && m_pNet->IsReady()" in source,
            "frame_state_refusal_is_distinct": "if (gameState && *gameState == SystemState::GS_FRONTEND)" in source,
            "chat_state_refusal_is_distinct": "if (!gameState || *gameState != SystemState::GS_PLAYING_GAME)" in source,
            "chat_menu_refusal_is_distinct": "if (!atMenu || *atMenu)" in source,
            "frame_read_is_null_guarded": "if (m_pGame)\n        gameState = DefinitiveGameSdkRead::TryRead" in source,
            "chat_read_is_null_guarded": "if (!m_pGame)\n            return;" in source,
        }
        record["sourceChecks"] = checks
        if not all(checks.values()):
            raise RuntimeError("CCore is missing a required guarded read or null check")

        env = dict(os.environ, TMP=str(scratch), TEMP=str(scratch), TMPDIR=str(scratch))
        env.pop("CL", None)
        env.pop("_CL_", None)
        modes = []
        if os.name == "nt":
            vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
            vs = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
                                          "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
            for name, define in (("de", "/DMTA_WITH_DEFINITIVE_ADAPTER"), ("classic", "")):
                executable = scratch / f"core_game_sdk_read_tests_{name}.exe"
                build_script = scratch / f"build_{name}.cmd"
                build_script.write_text(f'@echo off\ncall "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 >nul\n'
                                        f'if errorlevel 1 exit /b 1\ncl /nologo /EHsc /std:c++17 /W4 /WX {define} "{fixture}" '
                                        f'/Fo"{scratch}/" /Fe"{executable}"\n')
                modes.append((name, executable, [env["COMSPEC"], "/d", "/c", build_script.name], scratch))
        else:
            for name, define in (("de", "-DMTA_WITH_DEFINITIVE_ADAPTER"), ("classic", "")):
                executable = scratch / f"core_game_sdk_read_tests_{name}"
                command = ["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror"]
                if define:
                    command.append(define)
                command.extend((str(fixture), "-o", str(executable)))
                modes.append((name, executable, command, ROOT))

        record["modes"] = {}
        for name, executable, command, cwd in modes:
            result = {"compileExit": None, "testExit": None}
            compiled = subprocess.run(command, cwd=cwd, env=env, capture_output=True, text=True, timeout=120)
            result["compileExit"] = compiled.returncode
            result["compileOutput"] = compiled.stdout + compiled.stderr
            record["modes"][name] = result
            if compiled.returncode:
                raise RuntimeError(f"{name} focused C++ fixture did not compile")
            tested = subprocess.run([str(executable)], cwd=ROOT, env=env, capture_output=True, text=True, timeout=30)
            result["testExit"] = tested.returncode
            result["testOutput"] = tested.stdout + tested.stderr
            if tested.returncode:
                raise RuntimeError(f"{name} focused C++ fixture failed")
        record["success"] = all(result["testExit"] == 0 for result in record["modes"].values())
    finally:
        shutil.rmtree(scratch)
        record["scratchRemoved"] = not scratch.exists()
        (output / "result.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(output / "result.json")
    return 0 if record["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
