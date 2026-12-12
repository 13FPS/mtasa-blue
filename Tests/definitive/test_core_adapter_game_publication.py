"""Compile Core's adapter-game publication policy with controlled lifetime callbacks."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
from uuid import uuid4

ROOT = Path(__file__).resolve().parents[2]


def main():
    output = ROOT / "Build/mta-core-adapter-game-publication" / uuid4().hex
    output.mkdir(parents=True)
    scratch = ROOT / "Build/tmp" / f"core-adapter-game-publication-{uuid4().hex}"
    scratch.mkdir(parents=True)
    fixture = ROOT / "Tests/definitive/CoreAdapterGamePublicationTests.cpp"
    helper = ROOT / "Client/core/CGameAdapterPublication.h"
    core = ROOT / "Client/core/CCore.cpp"
    header = ROOT / "Client/core/CCore.h"
    module = ROOT / "Client/core/CGameAdapterModule.h"
    module_source = ROOT / "Client/core/CGameAdapterModule.cpp"
    record = {"success": False, "inputs": {}, "checks": {}}
    try:
        for path in (fixture, helper, core, header, module, module_source):
            record["inputs"][path.relative_to(ROOT).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()

        core_source = core.read_text(encoding="utf-8-sig")
        helper_source = helper.read_text(encoding="utf-8-sig")
        module_header = module.read_text(encoding="utf-8-sig")
        module_cpp = module_source.read_text(encoding="utf-8-sig")
        checks = {
            "getter_retries_or_revalidates_adapter_publication": (
                "m_GameInterfaceOwnership == GameInterfaceOwnership::AdapterBorrowed" in core_source
                and "return m_DefinitiveAdapter.IsOwnerThread() && TryPublishAdapterGameInterface() ? m_pGame : nullptr;" in core_source
                and "return TryPublishAdapterGameInterface() ? m_pGame : nullptr;" in core_source
            ),
            "getter_checks_core_thread_before_publication_state": (
                core_source.index("if (GetCurrentThreadId() != m_gameAdapterOwnerThread)", core_source.index("CGame* CCore::GetGame()"))
                < core_source.index("if (m_GameInterfaceOwnership", core_source.index("CGame* CCore::GetGame()"))
            ),
            "adapter_borrow_requires_owner_thread_and_readiness": (
                "GetCurrentThreadId() != m_gameAdapterOwnerThread || !m_DefinitiveAdapter.IsOwnerThread()" in core_source
                and "return m_DefinitiveAdapter.IsGameplayReady();" in core_source
            ),
            "destroy_revokes_before_adapter_stop":
                "m_gameAdapterPublication.Revoke(m_pGame);\n        m_GameInterfaceOwnership = GameInterfaceOwnership::None;\n        m_DefinitiveAdapter.Stop();" in core_source,
            "module_exposes_owner_thread_check": "bool IsOwnerThread() const noexcept" in module_header,
            "owner_thread_check_matches_adapter_owner": "return m_adapter && m_ownerThread == GetCurrentThreadId();" in module_cpp,
            "published_game_stays_pinned_across_temporary_readiness_loss":
                helper_source.index("if (!ready())") < helper_source.index("if (published)"),
            "constructor_gameplay_admission_remains":
                "if (!gameplayReady)\n            throw std::runtime_error(\"DE adapter gameplay unavailable: \"" in core_source,
            "startup_gate_remains":
                "if (!m_DefinitiveAdapter.IsGameplayReady())\n        throw std::runtime_error(\"DE adapter gameplay unavailable: \"" in core_source,
        }
        record["checks"] = checks
        if not all(checks.values()):
            raise RuntimeError("Core publication wiring or startup admission changed unexpectedly")

        executable = scratch / "core_adapter_game_publication_tests.exe" if os.name == "nt" else scratch / "core_adapter_game_publication_tests"
        env = dict(os.environ, TMP=str(scratch), TEMP=str(scratch), TMPDIR=str(scratch))
        env.pop("CL", None)
        env.pop("_CL_", None)
        if os.name == "nt":
            vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
            vs = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
                                          "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
            build_script = scratch / "build.cmd"
            build_script.write_text(f'@echo off\ncall "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 >nul\n'
                                    f'if errorlevel 1 exit /b 1\ncl /nologo /EHsc /std:c++17 /W4 /WX "{fixture}" '
                                    f'/Fo"{scratch}/" /Fe"{executable}"\n')
            command = [env["COMSPEC"], "/d", "/c", build_script.name]
        else:
            command = ["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", str(fixture), "-o", str(executable)]

        built = subprocess.run(command, cwd=scratch, env=env, capture_output=True, text=True, timeout=120)
        record["compileExit"] = built.returncode
        record["compileOutput"] = built.stdout + built.stderr
        if built.returncode:
            raise RuntimeError("The Core adapter game-publication policy fixture did not compile")
        tested = subprocess.run([str(executable)], cwd=ROOT, env=env, capture_output=True, text=True, timeout=30)
        record["testExit"] = tested.returncode
        record["testOutput"] = tested.stdout + tested.stderr
        if tested.returncode:
            raise RuntimeError("The Core adapter game-publication policy fixture failed")
        record["success"] = True
    finally:
        shutil.rmtree(scratch)
        record["scratchRemoved"] = not scratch.exists()
        (output / "result.json").write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print(output / "result.json")
    return 0 if record["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
