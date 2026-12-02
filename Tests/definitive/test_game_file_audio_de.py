"""Run the DE sound policy and file-playback SDK tests. Optionally decode installed compatible archives."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import struct
import tempfile
from uuid import uuid4

from cooked_audio_fixture import BANK, GENERIC, GRASS, POLICE, create_synthetic, damaged_roots, references
from retail_cooked_audio_fixture import select_retail_cases, write_original_ogg

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--audio-root", type=Path, help="directory with CONFIG, SFX and STREAMS")
    parser.add_argument("--cooked-root", type=Path, help="directory with extracted DE SFX and Streams packages")
    parser.add_argument("--all-cooked-groups", action="store_true", help="require a playable authored sample from all nine SFX groups and sixteen radio stations")
    parser.add_argument("--decode", action="store_true", help="decode selected archive samples with the staged x64 BASS library")
    args = parser.parse_args()
    selected = args.audio_root
    if selected and not selected.is_absolute():
        parser.error("--audio-root must identify an absolute directory")
    if args.all_cooked_groups and not args.cooked_root:
        parser.error("--all-cooked-groups requires --cooked-root")
    if args.cooked_root and not args.cooked_root.is_absolute():
        parser.error("--cooked-root must identify an absolute directory")
    out = ROOT / "Build/mta-game-file-audio" / uuid4().hex
    out.mkdir(parents=True)
    scratch = ROOT / "Build/tmp/game-file-audio"
    scratch.mkdir(parents=True, exist_ok=True)
    fixture = Path(__file__).with_name("GameFileAudioDETests.cpp")
    policy_fixture = Path(__file__).with_name("AudioEngineDETests.cpp")
    vehicle_fixture = Path(__file__).with_name("VehicleAudioSettingsTests.cpp")
    vehicle_manager = ROOT / "Client/game_sa/CVehicleAudioSettingsManagerSA.cpp"
    client_vehicle = ROOT / "Client/mods/deathmatch/logic/CClientVehicle.cpp"
    reader = ROOT / "Client/sdk/game/CAudioContainerFiles.cpp"
    cooked_sources = [ROOT / "Client/game_de" / name for name in ("CCookedAudioContainerDE.cpp", "CCookedStreamedWaveDE.cpp")]
    header = ROOT / "Client/sdk/game/CGame.h"
    manager = ROOT / "Client/mods/deathmatch/logic/CClientSoundManager.cpp"
    bass_dll = ROOT / "Bin/mods/deathmatch/x64/bass.dll"
    bass_lib = ROOT / "vendor/bass/lib/x64/bass.lib"
    inputs = [fixture, policy_fixture, vehicle_fixture, vehicle_manager, client_vehicle, ROOT / "Client/sdk/game/CVehicleAudioSettingsEntry.h",
              ROOT / "Client/game_sa/CVehicleAudioSettingsEntrySA.h", Path(__file__), fixture.with_name("GTASfxPlaybackFixture.h"), fixture.with_name("AudioContainerSyntheticArchives.h"),
              manager, reader, reader.with_suffix(".h"), header, ROOT / "Client/game_de/CGameFileAudioDE.h", ROOT / "Client/game_de/CGameModelLodResetDE.h",
              ROOT / "Client/sdk/game/CAudioEngine.h", ROOT / "Client/sdk/game/CAudioEngineSoundPolicy.h", ROOT / "Client/sdk/game/CAESoundManager.h",
              ROOT / "Client/game_de/CAudioEngineDE.h"]
    inputs.extend([*cooked_sources, *(p.with_suffix(".h") for p in cooked_sources), fixture.with_name("cooked_audio_fixture.py"), fixture.with_name("retail_cooked_audio_fixture.py"),
                   *sorted(fixture.with_name("fixtures").glob("de-cooked-tone-*.ogg"))])
    if args.decode:
        inputs.extend([bass_dll, bass_lib, ROOT / "vendor/bass/bass.h"])
    result = {"sources": {p.relative_to(ROOT).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs}, "cases": {}, "success": False}
    with tempfile.TemporaryDirectory(dir=scratch) as folder:
        work = Path(folder)
        # Compile the production public methods against the test's captured sound output.
        source = manager.read_text()
        start = source.index("    auto* audio = g_pGame->GetAudioContainer();")
        end = source.index("    OpenAudioStreamingSession(", start)
        (work / "GTASfxStatus.generated.inl").write_text(source[start:end])
        start = source.index("static void SetInitialGTASFXVolume(")
        end = source.index("int CClientSoundManager::GetFxEffectFromName(", start)
        (work / "GTASfxPlayback.generated.inl").write_text(source[start:end])
        methods = []
        for path, signature in [(vehicle_manager, "void CVehicleAudioSettingsManagerSA::SetNextSettings(CVehicleAudioSettingsEntry"),
                                (vehicle_manager, "bool CVehicleAudioSettingsManagerSA::HasPendingSettingsChange("),
                                (client_vehicle, "void CClientVehicle::ApplyAudioSettings(")]:
            source = path.read_text()
            start = source.index(signature)
            methods.append(source[start:source.index("\n}", start) + 2])
        (work / "VehicleAudioApplication.generated.inl").write_text("\n\n".join(methods))
        # Leave the audio method to the production DE override. Fail on any unexpected SDK call.
        methods = []
        for signature in re.findall(r"virtual\s+([^;{}]+);", header.read_text()):
            if "GetAudioContainer(" not in signature:
                signature = re.sub(r"\s*=\s*0\s*$", "", signature)
                methods.append(f"{signature} override {{ std::abort(); }}")
        (work / "OtherGameMethods.generated.h").write_text("class OtherGameMethods : public CGame { public:\n" + "\n".join(methods) + "\n};")
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        vs = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                                      "-property", "installationPath"], text=True).strip()
        options = ["/nologo", "/std:c++17", "/EHsc", "/W4", "/WX", "/MD", "/DWIN32", "/DNOMINMAX", "/DWIN32_LEAN_AND_MEAN",
                   "/D_CRT_SECURE_NO_WARNINGS", "/D_SCL_SECURE_NO_WARNINGS", "/D_CRT_NONSTDC_NO_DEPRECATE",
                   "/I" + str(ROOT / "Shared/sdk"), "/I" + str(ROOT / "Client/sdk"), "/I" + str(work),
                   "/external:I" + str(ROOT / "vendor/sparsehash/src/windows"), "/external:I" + str(ROOT / "vendor/sparsehash/src"),
                   "/external:W0"]
        archive_options = [*options, str(fixture), str(reader), *map(str, cooked_sources), "/Fe:audio-test.exe"]
        if args.decode:
            shutil.copyfile(bass_dll, work / "bass.dll")
            archive_options.extend(["/DMTA_TEST_BASS_DECODE", "/external:I" + str(ROOT / "vendor/bass"), str(bass_lib)])
        policy_options = [*options, str(policy_fixture), "/Fe:sound-policy-test.exe"]
        vehicle_options = [*options, str(vehicle_fixture), "/Fe:vehicle-audio-test.exe"]
        commands = [subprocess.list2cmdline(["cl", *opts]) for opts in (archive_options, policy_options, vehicle_options)]
        (work / "build.cmd").write_text(f'@echo off\ncall "{vs}/Common7/Tools/VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64\n'
                                        "if errorlevel 1 exit /b 1\n" + "\nif errorlevel 1 exit /b 1\n".join(commands) + "\n")
        env = dict(os.environ, TMP=folder, TEMP=folder)
        env.pop("CL", None)
        env.pop("_CL_", None)

        def run(name, args):
            with (out / (name + ".log")).open("wb") as log:
                return subprocess.run(args, cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=120).returncode

        result["compile"] = run("compile", [env["COMSPEC"], "/d", "/c", "build.cmd"])
        if result["compile"] == 0:
            exe = work / "audio-test.exe"
            result["cases"]["soundPolicy"] = run("soundPolicy", [work / "sound-policy-test.exe"])
            result["cases"]["vehicleAudio"] = run("vehicleAudio", [work / "vehicle-audio-test.exe"])
            result["cases"]["synthetic"] = run("synthetic", [exe])
            synthetic_expected = work / "synthetic-expected"
            synthetic_root = work / "synthetic-cooked"
            create_synthetic(synthetic_root, synthetic_expected)
            result["cases"]["syntheticCooked"] = run("syntheticCooked", [exe, "--synthetic-cooked", synthetic_root, synthetic_expected])
            for case, root in damaged_roots(work):
                name = "cooked-" + case
                result["cases"][name] = run(name, [exe, "--reject-cooked", root, "mixed" if case == "null-entry" else "invalid"])
            def run_catalog(name, root, require_all, originals=None):
                rows, groups = select_retail_cases(root, require_all)
                expected = work / (name + "-expected")
                present = [row for row in rows if row["status"] == "present"]
                expected.mkdir()
                if originals:
                    for i, row in enumerate(present):
                        target = expected / f"{i}.ogg"
                        write_original_ogg(root, row["sample"], target)
                        if target.read_bytes() != originals[row["sample"]].read_bytes():
                            raise ValueError(f"Synthetic source pages differ from their original tone at {row['sample']}")
                else:
                    for i, row in enumerate(present):
                        write_original_ogg(root, row["sample"], expected / f"{i}.ogg")
                plan = []
                for i, row in enumerate(rows):
                    ref_index = present.index(row) if row["status"] == "present" else -1
                    plan.append(f"{i} {row['sdkGroup']} {row['bank']} {row['index']} {ref_index}")
                    if ref_index >= 0:
                        data = (expected / f"{ref_index}.ogg").read_bytes()
                        row.update(bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
                (expected / "slots.txt").write_text("\n".join(plan) + "\n")
                rc = run(name, [exe, "--cooked-catalog", root, expected])
                log = (out / (name + ".log")).read_text()
                for idx, size in re.findall(r"^Matched source slot (\d+) \((\d+) bytes\)$", log, re.M):
                    row = rows[int(idx)]
                    row["matched"] = row["status"] == "present" and row["bytes"] == int(size)
                for idx in re.findall(r"^Rejected source slot (\d+)$", log, re.M):
                    row = rows[int(idx)]
                    row["matched"] = row["status"] != "present"
                for idx, freq, chans, frames in re.findall(r"Matched source slot (\d+) \(\d+ bytes\)\s+Ogg: (\d+) Hz, (\d+) channel\(s\), (\d+) decoded frames", log):
                    rows[int(idx)].update(rate=int(freq), channels=int(chans), decodedFrames=int(frames))
                result[name] = {"groups": groups, "cases": rows}
                result["cases"][name] = rc or int(not all(row.get("matched") for row in rows)
                                                  or (args.decode and not all(row.get("decodedFrames", 0) > 0 for row in present)))

            # Exercise discovery and the SDK slot mapping without an installed game. The
            # first existing footstep and radio clip intentionally occupy nonzero offsets.
            references(synthetic_root, BANK, "GTASoundBank", "Sounds", [None, "SFX/FEET/GENERIC/Absent", GENERIC])
            references(synthetic_root, "Streams/Bank_AA", "GTASoundBank", "Sounds", ["Streams/Unavailable", POLICE, None, POLICE])
            originals = {path: synthetic_expected / f"{i}.ogg" for i, path in enumerate((GENERIC, GRASS, POLICE))}
            run_catalog("syntheticCatalog", synthetic_root, False, originals)
            if args.cooked_root:
                result["selectedCookedRoot"] = str(args.cooked_root)
                result["decodedWithBass"] = args.decode
                try:
                    run_catalog("cookedCatalog", args.cooked_root, args.all_cooked_groups)
                except (ValueError, OSError, IndexError, struct.error) as error:
                    result["cases"]["cookedCatalog"] = 1
                    result["cookedCatalog"] = {"error": str(error)}
                    (out / "cookedCatalog-error.log").write_text(str(error) + "\n")
            if selected:
                result["selectedArchiveRoot"] = str(selected)
                result["cases"]["selectedArchives"] = run("selectedArchives", [exe, selected])
            result["success"] = not any(result["cases"].values())
    receipt = out / "test-result.json"
    receipt.write_text(json.dumps(result, indent=2) + "\n")
    print(receipt)
    return 0 if result["success"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
