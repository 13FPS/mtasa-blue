"""Exercise the DE CGame getters using objects from a normal Release x64 Game DE build."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[2]
HOST = Path(__file__).with_name("GameCameraAudioDETests.cpp")


def msvc_environment():
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    install = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
                                       "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip()
    command = f'call "{install}/Common7/Tools/VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64 >nul && set'
    result = subprocess.check_output(command, shell=True, text=True, errors="replace")
    env = {key.upper(): value for key, value in (line.split("=", 1) for line in result.splitlines() if "=" in line and not line.startswith("="))}
    env.update(VSLANG="1033")
    for name in ("CL", "_CL_", "LINK", "_LINK_", "MTA_DE_AUDIO_ROOT"):
        env.pop(name, None)
    return env


def missing_methods(diagnostics):
    # MSVC supplies the source declaration for each pure virtual. Only those
    # unimplemented slots get a rejecting override in the test receiver.
    errors = re.findall(r"\berror (C\d+):", diagnostics)
    if errors != ["C2259"]:
        raise RuntimeError("unexpected compiler diagnostics while enumerating SDK methods")
    decls = re.findall(r": is abstract\r?\n(.+?)\((\d+)(?:,\d+)?\): note: see declaration of '([^']+)'", diagnostics)
    if not decls or len(decls) != diagnostics.count(": is abstract"):
        raise RuntimeError("incomplete list of abstract methods")
    methods = []
    for filename, line, qualified_name in decls:
        lines = Path(filename.strip()).read_text(encoding="utf-8-sig").splitlines()
        signature = " ".join(lines[int(line) - 1:]).split(";", 1)[0].strip()
        match = re.fullmatch(r"virtual\s+(.+?)\s*=\s*0", signature)
        if not match:
            raise ValueError(signature)
        name = qualified_name.split("::")[-1]
        methods.append((name, match[1]))
    return methods


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("objects", type=Path, help="Game DE Release x64 intermediate directory")
    parser.add_argument("--cooked-root", type=Path, help="open retail FEET and police radio through the session's actual CGame virtual call")
    args = parser.parse_args()
    object_dir = args.objects.resolve()
    # An incremental build may leave obsolete objects in its intermediate directory.
    # Use only objects read by the normal module's linker.
    link_logs = list(object_dir.glob("*.tlog/link.read.1.tlog"))
    if len(link_logs) != 1:
        parser.error("expected the normal Game DE link trace in the object directory")
    expected = {path.stem + ".obj" for path in (ROOT / "Client/game_de").rglob("*.cpp")} | {"CAudioContainerFiles.obj"}
    expected_paths = {object_dir / name for name in expected}
    objects = sorted(expected_paths)
    # MSBuild can retain several prior link commands in a trace. One command
    # must account for the entire current source set, including the shared reader.
    link_commands = [line for line in link_logs[0].read_text(encoding="utf-16").splitlines() if line.startswith("^")]
    def project_objects(command):
        paths = map(Path, command[1:].split("|"))
        return {path for path in paths if path.parent == object_dir and path.suffix.lower() == ".obj"}

    if not all(obj.is_file() for obj in objects) or not any(project_objects(command) == expected_paths for command in link_commands):
        parser.error("the normal Game DE link did not include the current object set")
    required_objects = {"CGameClientServicesDE.obj", "CGameCameraAudioDE.obj", "CCameraCamsDE.obj", "CCameraTransitionDE.obj",
                        "CPoolsDE.obj", "CGameDE.obj", "GameSdkStrings.obj", "CGameObjectGroupResetDE.obj"}
    if required_objects.difference(obj.name for obj in objects):
        parser.error("build the current Game DE Release x64 project first")
    output = ROOT / "Build/definitive-recovery" / ("game-camera-audio-" + uuid4().hex)
    output.mkdir(parents=True)
    scratch = ROOT / "Build/tmp/game-camera-audio"
    scratch.mkdir(parents=True, exist_ok=True)
    env = msvc_environment()
    with tempfile.TemporaryDirectory(dir=scratch) as temporary:
        work = Path(temporary)
        env.update(TEMP=temporary, TMP=temporary)

        def run(name, args, check=True):
            if args[0] in ("lib", "cl"):
                args[0] = Path(env["VCTOOLSINSTALLDIR"]) / "bin/Hostx64/x64" / (args[0] + ".exe")
            proc = subprocess.run(args, cwd=work, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180)
            (output / (name + ".log")).write_bytes(proc.stdout)
            if check and proc.returncode:
                raise RuntimeError(f"{name} failed ({proc.returncode:#x}): {output / (name + '.log')}")
            return proc.stdout.decode(errors="replace")

        includes = [work, ROOT / "Shared/sdk", ROOT / "Client/sdk", ROOT / "Client/game_de",
                    ROOT / "vendor/sparsehash/src/windows", ROOT / "vendor/sparsehash/src"]
        options = ["/nologo", "/std:c++20", "/EHsc", "/MT", "/Gy", "/O2", "/DWIN32", "/DNOMINMAX",
                   "/DMTA_RELEASE", "/D_CRT_SECURE_NO_WARNINGS", "/D_SCL_SECURE_NO_WARNINGS", *["/I" + str(path) for path in includes]]
        types = {"Game": "mta::game_de::CGameClientServicesDE", "Settings": "mta::game_de::CGameSettingsDE", "Audio": "mta::game_de::CAudioEngineDE",
                 "Camera": "mta::game_de::CCameraTransitionDE", "Pools": "mta::game_de::CPoolsDE",
                 "Model": "mta::game_de::CModelInfoRequestDE", "LegacyGame": "CGame", "Streaming": "mta::game_de::CStreamingDE"}
        required_methods = {"Game": {"GetCamera", "GetAudioEngine", "GetAESoundManager", "GetSettings", "GetPools", "InitLocalPlayer", "GetModelInfo",
                                     "RestoreDefaultObjectGroupProperties", "RestoreObjectModelGroups"},
                            "Model": {"IsValid", "GetInterface", "GetModel", "GetRefCount"},
                            "Settings": {"GetVolumetricShadowsEnabledByVideoSetting", "IsDynamicPedShadowsEnabledByVideoSetting",
                                         "ResetVolumetricShadows", "ResetDynamicPedShadows", "UpdateFieldOfViewFromSettings", "GetNumVideoModes",
                                         "GetVideoModeInfo", "IsUnsafeResolution"},
                            "Audio": {"SetWorldSoundEnabled", "SetWorldSoundHandler"},
                            "Camera": {"GetTransitionState", "GetTransitionFOV", "GetTransitionMatrix", "IsInTransition"}}
        outstanding = {}
        settings_receivers = {"SetVolumetricShadowsEnabled", "SetDynamicPedShadowsEnabled", "SetFieldOfViewPlayer",
                              "SetFieldOfViewVehicle", "SetFieldOfViewVehicleMax"}
        for label, typename in types.items():
            probe = work / "probe.cpp"
            probe.write_text('#include "CGameClientServicesDE.h"\n#include "CGameSettingsDE.h"\n#include "CAudioEngineDE.h"\n'
                             '#include "CCameraTransitionDE.h"\n#include "CPoolsDE.h"\n#include "CModelInfoRequestDE.h"\n#include "CStreamingDE.h"\n'
                             + f"struct Receiver : {typename} {{}};\nvoid CheckAbstract(Receiver) {{}}\n")
            methods = missing_methods(run("inspect-" + label, ["cl", *options, "/Zs", probe], check=False))
            remaining = [name for name, _ in methods]
            if label != "LegacyGame":
                outstanding[label] = remaining
            forbidden = required_methods.get(label, set())
            if forbidden.intersection(remaining):
                raise RuntimeError(f"missing production {label} methods: {forbidden.intersection(remaining)}")
            (work / f"{label}.generated.inl").write_text("\n".join(sig + " override { std::abort(); }" for name, sig in methods
                                                                   if not (label == "Settings" and name in settings_receivers
                                                                           or label == "Model" and name == "GetParentID"
                                                                           or label == "LegacyGame" and name in ("GetBaseIDforTXD", "GetModelInfo"))))

        (work / "objects.rsp").write_text("\n".join(f'"{obj}"' for obj in objects))
        run("archive", ["lib", "/nologo", "/out:game.lib", "@objects.rsp"])
        # Deathmatch discovers the optional interface across the game DLL boundary.
        probe = work / "camera_client.cpp"
        lua_callback = ROOT / "Client/mods/deathmatch/logic/lua/CLuaFunctionDefs.Util.cpp"
        lua_source = lua_callback.read_text()
        start = lua_source.index("int CLuaFunctionDefs::GetValidPedModels(")
        (work / "get-valid-ped-models.inl").write_text(lua_source[start:lua_source.index("\n}", start) + 2])
        engine_defs = ROOT / "Client/mods/deathmatch/logic/luadefs/CLuaEngineDefs.cpp"
        engine_source = engine_defs.read_text()
        start = engine_source.index("std::variant<bool, CLuaMultiReturn<char, char>> CLuaEngineDefs::EngineGetModelVisibleTime(")
        (work / "get-model-visible-time.inl").write_text(engine_source[start:engine_source.index("\n}", start) + 2])
        catalog_fixture = HOST.with_name("LuaPedModelCatalogFixture.h")
        lua_dir = ROOT / "Bin/mods/deathmatch/x64"
        lua_dll, lua_lib = lua_dir / "lua5.1c.dll", lua_dir / "lua5.1c.lib"
        shutil.copy2(lua_dll, work / lua_dll.name)
        managers = []
        model_probes = []
        for kind in ("Player", "Object", "Vehicle"):
            manager = f"CClient{kind}Manager"
            source = ROOT / f"Client/mods/deathmatch/logic/{manager}.cpp"
            managers.append(source)
            code = source.read_text()
            start = code.index(f"bool {manager}::IsValidModel(")
            method = code[start:code.index("\n}", start) + 2]
            model_probes.append(f"class {manager} {{ public: static bool IsValidModel(unsigned long); }};\n"
                                + method + f'\nextern "C" __declspec(dllexport) bool CanUse{kind}Model(CGame* game, DWORD model) {{\n'
                                f'    g_pGame = game; return {manager}::IsValidModel(model);\n}}\n')
        probe.write_text('#include <windows.h>\n#include <cstdint>\n#include <SharedUtil.Defines.h>\n#include <SharedUtil.IntTypes.h>\n'
                         '#include <game/CCamera.h>\n#include <game/CCameraTransitionFOV.h>\n'
                         '#include <game/CCameraTransitionView.h>\n#include <game/CGameModelQuery.h>\n#include <game/CModelInfoBounds.h>\n'
                         '#include <game/CLocalPlayerPool.h>\nstatic CGame* g_pGame;\n' + "".join(model_probes)
                         + 'extern "C" __declspec(dllexport) MtaGame::CLocalPlayerPool* FindSelectedPool(CPools* pools) {\n'
                         '    return dynamic_cast<MtaGame::CLocalPlayerPool*>(pools);\n}\n'
                         + 'extern "C" __declspec(dllexport) bool ReadClientModelBounds(CGame* game, DWORD model, CBoundingBox* output) {\n'
                         '    auto sample = MtaGame::ReadModelBounds(game, model); if (!sample) return false; *output = *sample; return true;\n}\n'
                         + 'extern "C" __declspec(dllexport) bool ModelMetadataMatches(CGame* game, DWORD model, MtaGame::ModelKind kind) {\n'
                         '    return MtaGame::MatchesModel(game, model, kind, MtaGame::ModelQuery::Metadata);\n}\n'
                         + 'extern "C" __declspec(dllexport) const CCameraTransitionFOV* FindFovService(const CCamera* camera) {\n'
                         '    return dynamic_cast<const CCameraTransitionFOV*>(camera);\n}\n'
                         'extern "C" __declspec(dllexport) const CCameraTransitionView* FindViewService(const CCamera* camera) {\n'
                         '    return dynamic_cast<const CCameraTransitionView*>(camera);\n}\n'
                         '#include "LuaPedModelCatalogFixture.h"\n')
        run("client-dll", ["cl", *options, "/I" + str(ROOT / "vendor/lua/src"), "/I" + str(HOST.parent), "/LD", probe, "/Fe:camera_client.dll",
                           "/link", lua_lib])
        run("compile", ["cl", *options, HOST, "/Fe:host.exe", "/link", "game.lib", "camera_client.lib", "bcrypt.lib", "dxgi.lib",
                        "d3d12.lib", "user32.lib", "/OPT:REF"])
        if args.cooked_root:
            env["MTA_DE_AUDIO_ROOT"] = str(args.cooked_root.resolve(strict=True))
        execution = run("execute", [work / "host.exe", *(["--cooked"] if args.cooked_root else [])])
        checks = int(re.search(r"^Passed (\d+) DE game service checks\s*$", execution, re.M).group(1))
        sources = [HOST, Path(__file__), ROOT / "Client/game_de/CGameCameraAudioDE.h", ROOT / "Client/game_de/CGameCameraAudioDE.cpp",
                   ROOT / "Client/game_de/CGameObjectGroupResetDE.h", ROOT / "Client/game_de/CGameObjectGroupResetDE.cpp",
                   ROOT / "Client/game_de/CGameClientServicesDE.h", ROOT / "Client/game_de/CGameClientServicesDE.cpp",
                   ROOT / "Client/game_de/CCameraCamsDE.h", ROOT / "Client/game_de/CGameDE.h", ROOT / "Client/game_de/CGameDE.cpp",
                   ROOT / "Client/game_de/CModelInfoRequestDE.h", ROOT / "Client/game_de/CModelInfoRequestDE.cpp", ROOT / "Client/game_de/CModelInfoDE.h",
                   ROOT / "Client/game_de/CGameSettingsDE.h", ROOT / "Client/game_de/CGameDisplaySettingsDE.h",
                   ROOT / "Client/sdk/game/CGameSettingsProfile.h", ROOT / "Client/sdk/core/CCVarsInterface.h",
                   ROOT / "Client/game_de/CAudioEngineDE.h", ROOT / "Client/sdk/game/CAudioEngineSoundPolicy.h",
                   ROOT / "Client/game_de/GameSdkStrings.cpp", ROOT / "Shared/sdk/SString.hpp", ROOT / "Client/game_de/CCameraTransitionDE.h",
                   ROOT / "Client/game_de/CCameraTransitionDE.cpp", ROOT / "Client/game_de/CCameraSphereVisibleDE.cpp",
                   ROOT / "Client/game_de/CPoolsDE.h", ROOT / "Client/game_de/CPoolsDE.cpp",
                   ROOT / "Client/sdk/game/CCameraTransitionPose.h", ROOT / "Client/sdk/game/CCameraTransitionFOV.h",
                   ROOT / "Client/sdk/game/CCameraTransitionView.h", ROOT / "Client/sdk/game/CGameModelQuery.h",
                   ROOT / "Client/sdk/game/CModelInfoLookup.h", ROOT / "Client/sdk/game/CGameModelVisibleTime.h",
                   ROOT / "Client/sdk/game/CModelInfoBounds.h", ROOT / "Client/sdk/game/CLocalPlayerPool.h",
                   ROOT / "Shared/mods/deathmatch/logic/lua/CLuaMultiReturn.h", engine_defs, *managers, ROOT / "Shared/sdk/CMatrix.h",
                   lua_callback, catalog_fixture, lua_dll, lua_lib, *(ROOT / "vendor/lua/src" / h for h in ("lua.h", "luaconf.h", "lauxlib.h"))]
        record = {"success": True, "checks": checks, "abstractMethods": outstanding, "normalObjects": str(object_dir), "normalObjectCount": len(objects),
                  "retailAudioRoot": env["MTA_DE_AUDIO_ROOT"] if args.cooked_root else None,
                  "linkTraceSha256": hashlib.sha256(link_logs[0].read_bytes()).hexdigest(),
                  "sources": {str(path.relative_to(ROOT)): hashlib.sha256(path.read_bytes()).hexdigest() for path in sources},
                  "linkedObjects": {obj.name: hashlib.sha256(obj.read_bytes()).hexdigest() for obj in objects if obj.name in required_objects}}
        (output / "verification.json").write_text(json.dumps(record, indent=2) + "\n")
    print(output / "verification.json")


if __name__ == "__main__":
    main()
