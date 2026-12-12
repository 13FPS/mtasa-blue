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
    # Constructing the real local-player factory also links the adapter's
    # script-sample reader. Use its normal link dependency from the same build.
    detours = next((path for command in reversed(link_commands) if project_objects(command) == expected_paths
                    for path in map(Path, command[1:].split("|")) if path.name.lower() == "detours.lib" and path.is_file()), None)
    if detours is None:
        parser.error("the Game DE link trace must identify its Detours library")
    required_objects = {"CGameClientServicesDE.obj", "CGameCameraAudioDE.obj", "CCameraCamsDE.obj", "CCameraTransitionDE.obj",
                        "CGameClientManagersDE.obj", "CGameClientLifecycleDE.obj", "CGameEnvironmentDE.obj",
                        "CGameServiceBindingDE.obj", "CGamePreparedBorrowDE.obj", "CSettingsSessionDE.obj", "CCameraSessionDE.obj",
                        "CAudioSessionDE.obj", "CStreamingSessionDE.obj", "CStreamingDE.obj",
                        "CGameSessionProductsDE.obj", "CGamePreparedSessionDE.obj",
                        "CLocalPlayerSelectionDE.obj", "CGameLoadedSessionDE.obj", "GameAdapter.obj", "NativeClockService.obj", "CPlayerPedCompositionDE.obj",
                        "NativeCameraDataMemory.obj", "NativeWorldPedAccess.obj", "NativeWorldMembershipMemory.obj", "CPlayerPedSpawnDE.obj",
                        "CPlayerMotionDE.obj", "NativeWorldPoolMatrixMemory.obj", "NativeWorldBoundRectCalls.obj",
                        "NativeWorldAddDomain.obj", "NativeWorldAddEntryCalls.obj", "NativeWorldAddEntryMemory.obj", "NativeWorldRemoveDomain.obj",
                        "CPoolsDE.obj", "CGameDE.obj", "CGameStockPlayerModelsDE.obj", "GameSdkStrings.obj", "CGameObjectGroupResetDE.obj",
                        "CWorldSessionDE.obj", "CWorldGroundDE.obj", "CWorldLineDE.obj", "CWorldAreaDE.obj", "CWorldJetpackHeightDE.obj",
                        "CWorldPropertiesDE.obj", "CWorldRailDE.obj", "CWorldTraceDE.obj", "CAnimSessionDE.obj",
                        "CWorldIgnoreEntityDE.obj", "CAnimManagerDE.obj", "CModelInfoCJDE.obj",
                        "CGameObjectGroupsDE.obj", "CObjectGroupPhysicalPropertiesDE.obj"}
    if required_objects.difference(obj.name for obj in objects):
        parser.error("build the current Game DE Release x64 project first")
    # A parallel rebuild or fixture edit must invalidate the run. In
    # particular, do not report the hashes of a newer world implementation
    # against an executable assembled from earlier object files.
    img_source = ROOT / "Client/mods/deathmatch/logic/CClientIMG.cpp"
    img_header = img_source.with_suffix(".h")
    session_sources = [img_header, img_source, HOST.with_name("StreamingClientFixture.h"), HOST.with_name("ClientSessionOwner.inl"),
                       *(HOST.with_name(f"{service}Session{kind}.inl") for service in ("Settings", "Audio", "Camera", "Streaming")
                         for kind in ("Owner", "Checks")),
                       *(ROOT / "Client/game_de" / f"{stem}.{ext}" for stem in ("CGameDE", "CGameServiceBindingDE", "CGamePreparedBorrowDE",
                           "CGameClientServicesDE", "CGameClientLifecycleDE", "CSettingsSessionDE", "CCameraSessionDE", "CAudioSessionDE",
                           "CStreamingSessionDE", "CStreamingDE") for ext in ("cpp", "h") if stem != "CGameClientLifecycleDE" or ext == "cpp"),
                       HOST.with_name("LocalPlayerOwnerFixtures.inl"), HOST.with_name("PlayerInteractionOwner.inl"),
                       ROOT / "Client/sdk/game/CLocalPlayerSkinObservation.h",
                       HOST.with_name("PlayerMotionOwner.inl"), HOST.with_name("PlayerPoseOwner.inl"),
                       *(ROOT / "Client/game_de" / name for name in (
                           "CGameLoadedSessionDE.cpp", "CGameLoadedSessionDE.h", "CGameSessionClientDE.h", "CGamePreparedSessionDE.h",
                           "CLocalPlayerSelectionDE.cpp", "CLocalPlayerSelectionDE.h", "CLocalPlayerPoolSessionDE.h",
                           "CLocalPlayerSdkFactoryDE.h", "CPlayerPedCompositionDE.cpp", "NativePedEntityAccess.h", "NativeWorldEntityAccess.h",
                           "CPlayerPedSpawnDE.cpp", "NativePlayerSpawnAccess.h", "NativePlayerStateAccess.h", "NativePlayerStateOwner.h",
                           "NativePlayerMotionAccess.h", "NativePlayerEntityStatusAccess.h",
                           "NativePlayerTaskManager.h", "NativePlayerTaskReset.h", "NativeTaskPoolReader.cpp", "NativeTaskPoolReader.h",
                           "NativeWorldEntryFence.h", "NativeWorldStaticMembership.h",
                           "NativePlayerMovingListAccess.h", "NativePlayerMovingListOwner.h", "NativeWorldPedAccess.h",
                           "NativePlayerVehicleAccess.h", "NativePlayerVehicleProfile.h", "NativeCameraFovWrite.h",
                           "NativeLocalPlayerAppearanceAccess.h", "CPlayerCameraObservationDE.h", "NativePlayerIntelligenceAccess.h",
                           "CLocalPlayerFactoryDE.h", "CPlayerPedCompositionDE.h",
                           "CPedIntelligenceDE.h", "CPedIntelligenceDE.cpp", "CTaskManagerDE.h", "CTaskManagerDE.cpp",
                           "CPlayerPedCompositionDE.cpp", "CPlayerPedSpawnDE.cpp", "CPlayerOperationDE.h",
                           "CPlayerInteractionDE.cpp", "CPlayerMotionDE.cpp", "NativePedMetadataAccess.h", "NativePedMetadataMemory.cpp",
                           "NativeCameraSessionAccess.h", "CGameWorldIplDE.cpp", "GameAdapter.cpp",
                           "NativePlayerStateProfile.h", "NativeWorldPedAccess.cpp", "NativeWorldMembershipMemory.cpp", "NativeWorldMembershipMemory.h",
                           "NativeClockService.cpp", "NativeCameraObservationAccess.h", "CameraTransitionSource.h", "NativeCameraUpdateProfile.h",
                           "NativeCameraDataMemory.cpp", "NativeCameraDataMemory.h", "NativeCameraDataProfile.h")),
                       ROOT / "Shared/sdk/enums/PedState.h", ROOT / "Shared/sdk/enums/PedMoveState.h",
                       ROOT / "Client/game_de/CGameSessionProductsDE.h",
                       ROOT / "Client/game_de/CGameSessionProductsDE.cpp", ROOT / "Client/game_de/NativeClientServiceProviders.h",
                       ROOT / "Client/game_de/CGamePreparedSessionDE.cpp", ROOT / "Client/sdk/game/CGameSessionPreparation.h",
                       *sorted((ROOT / "Client/game_de").glob("Native*SessionAccess.h"))]
    watched = [detours, *session_sources, HOST, Path(__file__), HOST.with_name("LuaWorldFixture.h"), HOST.with_name("GamePresentationChecks.inl"),
               ROOT / "Client/sdk/game/CWorld.h", ROOT / "Client/sdk/game/CColPoint.h",
               ROOT / "Client/mods/deathmatch/logic/luadefs/CLuaEngineDefs.cpp",
               ROOT / "Client/mods/deathmatch/logic/CStaticFunctionDefinitions.cpp",
               ROOT / "Client/game_de/CGameClientServicesDE.h", link_logs[0],
               *sorted((ROOT / "Client/game_de").glob("CWorld*DE.*")),
               *sorted((ROOT / "Client/game_de").glob("NativeWorld*Access.h")),
               *(ROOT / "Client/game_de" / f"NativeWorld{stem}.{ext}" for stem in (
                   "PoolMatrixMemory", "BoundRectCalls", "AddDomain", "AddEntryCalls", "AddEntryMemory", "RemoveDomain") for ext in ("cpp", "h")),
               *(HOST.with_name(f"World{group}{kind}.inl") for group in ("Entity", "Properties", "Rail", "Trace")
                 for kind in ("Owner", "Checks")), *(obj for obj in objects if obj.name in required_objects)]
    initial = {path: hashlib.sha256(path.read_bytes()).hexdigest() for path in watched}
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
                    ROOT / "vendor/sparsehash/src/windows", ROOT / "vendor/sparsehash/src", ROOT / "vendor"]
        options = ["/nologo", "/std:c++20", "/Zc:__cplusplus", "/EHsc", "/MT", "/Gy", "/O2", "/DWIN32", "/DNOMINMAX",
                   "/DMTA_RELEASE", "/D_CRT_SECURE_NO_WARNINGS", "/D_SCL_SECURE_NO_WARNINGS", *["/I" + str(path) for path in includes]]
        types = {"Game": "mta::game_de::CGameClientServicesDE", "Settings": "mta::game_de::CGameSettingsDE", "Audio": "mta::game_de::CAudioEngineDE",
                 "Camera": "mta::game_de::CCameraTransitionDE", "Pools": "mta::game_de::CPoolsDE", "World": "mta::game_de::CWorldSessionDE",
                 "Model": "mta::game_de::CModelInfoRequestDE", "AnimManager": "mta::game_de::CAnimSessionDE",
                 "LegacyGame": "CGame", "Core": "CCoreInterface", "Streaming": "mta::game_de::CStreamingDE", "Store": "CColStore", "Item": "CWeapon",
                 "Adapter": "mta::game_de::IGameAdapter", "Hud": "CHud", "Fires": "CFireManager"}
        concrete = {"Game", "World", "AnimManager"}
        for service in ("Camera", "Settings", "Audio", "Streaming"):
            label = service + "Session"
            types[label] = f"mta::game_de::C{label}DE"
            concrete.add(label)
        required_methods = {"Model": {"IsValid", "GetInterface", "GetModel", "GetRefCount"},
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
                             '#include "CAnimManagerDE.h"\n#include "CWorldSessionDE.h"\n#include <game/CColStore.h>\n'
                             '#include "CGameSessionProductsDE.h"\n#include "CStreamingSessionDE.h"\n'
                             '#include <game/CWeapon.h>\n#include <game/CHud.h>\n#include <game/CFireManager.h>\n'
                             + ('#include <SharedUtil.h>\n#include <core/CCoreInterface.h>\n' if label == "Core" else "")
                             + (f"using Receiver = {typename};\n" if label in concrete
                                else f"struct Receiver : {typename} {{}};\n")
                             + "void CheckAbstract(Receiver) {}\n")
            if label in concrete:
                # Missing SDK methods must fail the build, including those
                # that aren't directly invoked by this controlled host.
                run("inspect-" + label, ["cl", *options, "/Zs", probe])
                outstanding[label] = []
                continue
            methods = missing_methods(run("inspect-" + label, ["cl", *options, "/Zs", probe], check=False))
            remaining = [name for name, _ in methods]
            if label not in ("LegacyGame", "Core", "Store", "Item", "Adapter", "Hud", "Fires"):
                outstanding[label] = remaining
            forbidden = required_methods.get(label, set())
            if forbidden.intersection(remaining):
                raise RuntimeError(f"missing production {label} methods: {forbidden.intersection(remaining)}")
            (work / f"{label}.generated.inl").write_text("\n".join(sig + " override { std::abort(); }" for name, sig in methods
                                                                   if not (label == "Settings" and name in settings_receivers
                                                                           or label == "Core" and name == "LogEvent"
                                                                           or label == "Pools" and name in ("GetBuildingsPool", "GetDummyPool")
                                                                           or label == "Item" and name in ("Destroy", "GetPed", "GetSlot")
                                                                           or label == "Store" and name in ("AddRef", "RemoveRef", "HasCollisionLoaded")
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
        start = engine_source.index("bool EngineStreamingSetBufferSize(")
        (work / "set-streaming-buffer.inl").write_text(engine_source[start:engine_source.index("\n}", start) + 2])
        img_types = img_header.read_text()
        (work / "streaming-file-types.inl").write_text(img_types[img_types.index("struct tImgFileInfo"):img_types.index("class CClientIMG :")])
        img = img_source.read_text()
        start = img.index("struct ScopedImageUpdate")
        (work / "image-update.inl").write_text(img[start:img.index("\n    };", start) + len("\n    };")])
        for method in ("LinkModel", "UnlinkModel", "StreamDisable"):
            start = img.index(f"bool CClientIMG::{method}(")
            (work / f"{method}.inl").write_text(img[start:img.index("\n}", start) + 2])
        start = engine_source.index("std::variant<bool, CLuaMultiReturn<char, char>> CLuaEngineDefs::EngineGetModelVisibleTime(")
        (work / "get-model-visible-time.inl").write_text(engine_source[start:engine_source.index("\n}", start) + 2])
        catalog_fixture = HOST.with_name("LuaPedModelCatalogFixture.h")
        object_fixture = HOST.with_name("LuaObjectGroupFixture.h")
        world_fixture = HOST.with_name("LuaWorldFixture.h")
        static_defs = ROOT / "Client/mods/deathmatch/logic/CStaticFunctionDefinitions.cpp"
        static_source = static_defs.read_text()
        start = static_source.index("bool CStaticFunctionDefinitions::ResetAllSurfaceInfo(")
        end = static_source.index("\n}", static_source.index("bool CStaticFunctionDefinitions::ResetSurfaceInfo(", start)) + 2
        world_methods = static_source[start:end] + "\n"
        start = engine_source.index("int CLuaEngineDefs::EngineSetSurfaceProperties(")
        end = engine_source.index("\n}", engine_source.index("int CLuaEngineDefs::EngineResetSurfaceProperties(", start)) + 2
        (work / "surface-methods.inl").write_text(world_methods + engine_source[start:end] + "\n")
        enum_source = lua_callback.with_name("CLuaFunctionParseHelpers.cpp")
        surface_names = [line for line in enum_source.read_text().splitlines() if line.startswith("ADD_ENUM(SURFACE_PROPERTY_")]
        (work / "surface-names.inl").write_text("\n".join(surface_names) + "\n")
        names = [line for line in enum_source.read_text().splitlines() if line.startswith("ADD_ENUM(ObjectGroupPhysicalProperties::Modifiable::")]
        (work / "object-group-names.inl").write_text("\n".join(names) + "\n")
        start = engine_source.rindex("\n", 0, engine_source.index(" g_GroupPropertiesSettersFloat{")) + 1
        (work / "object-groups.inl").write_text(engine_source[start:engine_source.index("uint CLuaEngineDefs::EngineGetModelFlags(", start)])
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
        ped_source_path = ROOT / "Client/mods/deathmatch/logic/CClientPed.cpp"
        ped_source = ped_source_path.read_text(encoding="utf-8-sig")

        def production_ped_method(signature):
            start = ped_source.index(signature)
            return ped_source[start:ped_source.index("\n}", start) + 2]

        ped_ground_methods = "\n".join(production_ped_method(signature) for signature in
                                          ("float CClientPed::GetDistanceFromGround()", "bool CClientPed::IsOnGround(bool checkVehicles)"))
        ped_ground_probe = ('#include <CVector.h>\n#include <CVector2D.h>\n#include <SharedUtil.Math.h>\n#include <game/CGame.h>\n#include <game/CWorld.h>\n'
                            '#include <game/CPed.h>\n#include <stdexcept>\nusing namespace SharedUtil;\n'
                            'class CClientPed { public:\n'
                            '    explicit CClientPed(const CVector& position) : position(position) {}\n'
                            '    void GetPosition(CVector& output) const { output = position; }\n'
                            '    float GetDistanceFromGround(); bool IsOnGround(bool checkVehicles);\n'
                            '    CVector position; CPed* m_pPlayerPed{};\n};\n' + ped_ground_methods + '\n'
                            'extern "C" __declspec(dllexport) bool ProbeClientPedGroundDistance(CGame* game, float x, float y, float z, float* distance) noexcept {\n'
                            '    if (!game || !distance) return false; g_pGame = game; CClientPed ped(CVector(x, y, z));\n'
                            '    try { *distance = ped.GetDistanceFromGround(); return true; } catch (...) { return false; }\n}\n'
                            'extern "C" __declspec(dllexport) bool ProbeClientPedIsOnGround(CGame* game, float x, float y, float z, bool* isOnGround) noexcept {\n'
                            '    if (!game || !isOnGround) return false; g_pGame = game; CClientPed ped(CVector(x, y, z));\n'
                            '    try { *isOnGround = ped.IsOnGround(true); return true; } catch (...) { return false; }\n}\n'
                            'extern "C" __declspec(dllexport) bool ProbeClientPedGroundRefusal(CGame* game, float x, float y, float z) noexcept {\n'
                            '    if (!game) return false; g_pGame = game; CClientPed ped(CVector(x, y, z));\n'
                            '    try { (void)ped.GetDistanceFromGround(); } catch (const std::runtime_error&) { return true; } catch (...) { return false; }\n'
                            '    return false;\n}\n')
        probe.write_text('#include <windows.h>\n#include <cstdint>\n#include <SharedUtil.Defines.h>\n#include <SharedUtil.IntTypes.h>\n'
                         '#include <game/CCamera.h>\n#include <game/CCameraTransitionFOV.h>\n'
                         '#include <game/CCameraTransitionView.h>\n#include <game/CGameModelQuery.h>\n#include <game/CModelInfoBounds.h>\n'
                         '#include <game/CLocalPlayerPool.h>\nstatic CGame* g_pGame;\n' + ped_ground_probe + "".join(model_probes)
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
                         '#include "LuaPedModelCatalogFixture.h"\n#pragma push_macro("ADD_ENUM")\n#undef ADD_ENUM\n'
                         '#include "StreamingClientFixture.h"\n#include "LuaObjectGroupFixture.h"\n#include "LuaWorldFixture.h"\n#pragma pop_macro("ADD_ENUM")\n')
        run("client-dll", ["cl", *options, "/I" + str(ROOT / "vendor/lua/src"), "/I" + str(HOST.parent), "/LD", probe, "/Fe:camera_client.dll",
                           "/link", lua_lib])
        run("compile", ["cl", *options, HOST, "/Fe:host.exe", "/link", "game.lib", "camera_client.lib", detours, "bcrypt.lib", "dxgi.lib",
                        "d3d12.lib", "user32.lib", "/OPT:REF"])
        if args.cooked_root:
            env["MTA_DE_AUDIO_ROOT"] = str(args.cooked_root.resolve(strict=True))
        execution = run("execute", [work / "host.exe", *(["--cooked"] if args.cooked_root else [])])
        checks = int(re.search(r"^Passed (\d+) DE game service checks\s*$", execution, re.M).group(1))
        sources = [*session_sources, HOST, Path(__file__), ROOT / "Client/game_de/CGameCameraAudioDE.h", ROOT / "Client/game_de/CGameCameraAudioDE.cpp",
                   ROOT / "Client/game_de/CGameObjectGroupResetDE.h", ROOT / "Client/game_de/CGameObjectGroupResetDE.cpp",
                   ROOT / "Client/game_de/CGameObjectGroupsDE.cpp", ROOT / "Client/game_de/NativeObjectGroupResourceAccess.h",
                   ROOT / "Client/game_de/CObjectGroupPhysicalPropertiesDE.h", ROOT / "Client/game_de/CObjectGroupPhysicalPropertiesDE.cpp",
                   ROOT / "Client/game_de/NativeObjectGroupPropertiesAccess.h", ROOT / "Client/game_de/NativeObjectGroupPropertiesProfile.h",
                   ROOT / "Client/sdk/game/CObjectGroupPhysicalProperties.h",
                   ROOT / "Client/game_de/CGameClientServicesDE.h", ROOT / "Client/game_de/CGameClientServicesDE.cpp",
                   *sorted((ROOT / "Client/game_de").glob("CGameClientManagersDE.*")), ROOT / "Client/game_de/CGameClientLifecycleDE.cpp",
                   ROOT / "Client/game_de/NativeGameLifecycleAccess.h", ROOT / "Client/game_de/NativeGameEnvironmentAccess.h",
                   *sorted((ROOT / "Client/game_de").glob("CGameEnvironmentDE.*")), HOST.with_name("GameEnvironmentOwner.inl"),
                   HOST.with_name("GameEnvironmentChecks.inl"), HOST.with_name("GameClientLifecycleChecks.inl"),
                   HOST.with_name("GameClientLifecycleOwner.inl"), ROOT / "Client/sdk/game/CWorldCheatPolicy.h", ROOT / "Client/sdk/game/CWeapon.h",
                   HOST.with_name("GamePresentationChecks.inl"), ROOT / "Client/sdk/game/CGamePresentationPolicy.h",
                   ROOT / "Client/game_de/NativePresentationPolicyAccess.h", ROOT / "Client/sdk/game/CGameAdapter.h",
                   ROOT / "Client/game_de/CAnimManagerDE.h", ROOT / "Client/game_de/CAnimManagerDE.cpp",
                   *sorted((ROOT / "Client/game_de").glob("CWorld*DE.*")), ROOT / "Client/sdk/game/CWorld.h",
                   *sorted((ROOT / "Client/game_de").glob("NativeWorld*Access.h")),
                   *sorted((ROOT / "Client/game_de").glob("CAnimSessionDE.*")),
                   *(HOST.with_name(f"World{group}{kind}.inl") for group in ("Entity", "Properties", "Rail", "Trace")
                     for kind in ("Owner", "Checks")),
                   ROOT / "Client/game_de/NativeCollisionStoreAccess.h", ROOT / "Client/sdk/game/CColStore.h", ROOT / "Client/sdk/game/CPed.h",
                   ROOT / "Client/game_de/CCameraCamsDE.h", ROOT / "Client/game_de/CGameDE.h", ROOT / "Client/game_de/CGameDE.cpp",
                   ROOT / "Client/game_de/CModelInfoFlagResetDE.h",
                   ROOT / "Client/game_de/CModelInfoCJDE.h", ROOT / "Client/game_de/CGameStockPlayerModelsDE.cpp",
                   ROOT / "Client/game_de/NativeModelBackingReferenceController.cpp", ROOT / "Client/sdk/core/CCoreInterface.h",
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
                   ped_source_path, ROOT / "Shared/sdk/SharedUtil.Math.h", ROOT / "Shared/sdk/CVector.h", ROOT / "Shared/sdk/CVector2D.h",
                   ROOT / "Client/sdk/game/CGame.h",
                   object_fixture, world_fixture, static_defs, ROOT / "Client/sdk/game/CColPoint.h", enum_source, ROOT / "Client/sdk/game/CFxManager.h", ROOT / "Client/sdk/game/CObjectGroupPhysicalProperties.h",
                   ROOT / "Shared/sdk/enums/ObjectGroupPhysicalProperties.h", lua_callback, catalog_fixture,
                   lua_dll, lua_lib, *(ROOT / "vendor/lua/src" / h for h in ("lua.h", "luaconf.h", "lauxlib.h"))]
        record = {"success": True, "checks": checks, "abstractMethods": outstanding, "normalObjects": str(object_dir), "normalObjectCount": len(objects),
                  "retailAudioRoot": env["MTA_DE_AUDIO_ROOT"] if args.cooked_root else None,
                  "linkTraceSha256": hashlib.sha256(link_logs[0].read_bytes()).hexdigest(),
                  "detours": {"path": str(detours), "sha256": initial[detours]},
                  "sources": {str(path.relative_to(ROOT)): hashlib.sha256(path.read_bytes()).hexdigest() for path in sources},
                  "linkedObjects": {obj.name: hashlib.sha256(obj.read_bytes()).hexdigest() for obj in objects if obj.name in required_objects}}
        for path, digest in initial.items():
            if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
                raise RuntimeError(f"input changed during the game service checks: {path}")
        record["worldInputsUnchanged"] = True
        record["sessionInputsUnchanged"] = True
        (output / "verification.json").write_text(json.dumps(record, indent=2) + "\n")
    print(output / "verification.json")


if __name__ == "__main__":
    main()
