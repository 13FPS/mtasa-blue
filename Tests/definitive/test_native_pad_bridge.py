"""Check the actual diagnostic bridge's native-reader ABI in a non-game host."""

import argparse
import ctypes
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module", type=Path)
    args = parser.parse_args()
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.GetModuleHandleW.restype = ctypes.c_void_p
    kernel32.GetModuleHandleW.argtypes = [ctypes.c_wchar_p]
    renderer_before = {
        name: kernel32.GetModuleHandleW(name)
        for name in ("d3dx9_43.dll", "d3d9.dll")
    }
    bridge = ctypes.CDLL(str(args.module.resolve(strict=True)))
    checks = 0

    def check(condition, why):
        nonlocal checks
        checks += 1
        if not condition:
            raise RuntimeError(why)

    signatures = {
        "DE_ApiVersion": (ctypes.c_uint32, []),
        "DE_BindRuntime": (ctypes.c_int, []),
        "DE_NativePadBind": (ctypes.c_int, []),
        "DE_NativePadCapture": (ctypes.c_int, []),
        "DE_NativePadRead": (ctypes.c_uint32, [ctypes.c_uint32] * 3),
        "DE_NativeDeviceRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_NativePadReset": (None, []),
        "DE_Disconnect": (None, []),
        "DE_ControllerCurrentMask": (ctypes.c_uint32, []),
        "DE_MtaMovementBegin": (ctypes.c_int, []),
        "DE_MtaMovementSubmit": (ctypes.c_int, [ctypes.c_uint32]),
        "DE_MtaMovementCapture": (ctypes.c_int, []),
        "DE_MtaMovementRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_MtaMovementEnd": (ctypes.c_int, []),
        "DE_CoreStartupBegin": (ctypes.c_int, []),
        "DE_CoreStartupPoll": (ctypes.c_int, []),
        "DE_CoreStartupCancel": (ctypes.c_int, []),
        "DE_CoreStartupRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreInputBegin": (ctypes.c_int, []),
        "DE_CoreInputCapture": (ctypes.c_int, []),
        "DE_CoreInputRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreMovementBegin": (ctypes.c_int, []),
        "DE_CoreMovementCapture": (ctypes.c_int, []),
        "DE_CoreMovementRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreRenderBegin": (ctypes.c_int, []),
        "DE_CoreRenderCapture": (ctypes.c_int, []),
        "DE_CoreRenderRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreRenderApiVersionV2": (ctypes.c_uint32, []),
        "DE_CoreRenderBeginV2": (ctypes.c_int, [ctypes.c_uint32]),
        "DE_CoreRenderCaptureV2": (ctypes.c_int, []),
        "DE_CoreRenderReadV2": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreRenderApiVersionV3": (ctypes.c_uint32, []),
        "DE_CoreRenderBeginV3": (ctypes.c_int, [ctypes.c_uint32]),
        "DE_CoreRenderCaptureV3": (ctypes.c_int, []),
        "DE_CoreRenderReadV3": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreRenderApiVersionV4": (ctypes.c_uint32, []),
        "DE_CoreRenderBeginV4": (ctypes.c_int, [ctypes.c_uint32]),
        "DE_CoreRenderCaptureV4": (ctypes.c_int, []),
        "DE_CoreRenderReadV4": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreRenderApiVersionV5": (ctypes.c_uint32, []),
        "DE_CoreRenderBeginV5": (ctypes.c_int, [ctypes.c_uint32]),
        "DE_CoreRenderCaptureV5": (ctypes.c_int, []),
        "DE_CoreRenderReadV5": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreRenderApiVersionV6": (ctypes.c_uint32, []),
        "DE_CoreRenderBeginV6": (ctypes.c_int, [ctypes.c_uint32]),
        "DE_CoreRenderCaptureV6": (ctypes.c_int, []),
        "DE_CoreRenderReadV6": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreGuiStartupApiVersion": (ctypes.c_uint32, []),
        "DE_CoreGuiStartupBegin": (ctypes.c_int, []),
        "DE_CoreGuiStartupCapture": (ctypes.c_int, []),
        "DE_CoreGuiStartupRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_CoreGuiSurfaceApiVersion": (ctypes.c_uint32, []),
        "DE_CoreGuiSurfaceBegin": (ctypes.c_int, []),
        "DE_CoreGuiSurfaceCapture": (ctypes.c_int, []),
        "DE_CoreGuiSurfaceRead": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_FrontendRuntimeApiVersionV1": (ctypes.c_uint32, []),
        "DE_FrontendRuntimeStartV1": (ctypes.c_uint32, []),
        "DE_FrontendRuntimeCommandV1": (ctypes.c_int, [ctypes.c_uint32] * 3),
        "DE_FrontendRuntimeHeartbeatV1": (ctypes.c_int, [ctypes.c_uint32]),
        "DE_FrontendRuntimePollV1": (ctypes.c_int, []),
        "DE_FrontendRuntimeCaptureV1": (ctypes.c_int, []),
        "DE_FrontendRuntimeReadV1": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_LocalInputRuntimeApiVersionV1": (ctypes.c_uint32, []),
        "DE_LocalInputRuntimeStartV1": (ctypes.c_uint32, []),
        "DE_LocalInputRuntimeCaptureV1": (ctypes.c_int, []),
        "DE_LocalInputRuntimeReadV1": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_LocalPlayerPublishV1": (ctypes.c_int, [ctypes.c_uint32] * 11),
        "DE_NativeLocalPlayerGenerationV1": (ctypes.c_uint32, [ctypes.c_uint32]),
        "DE_LocalPlayerDeliveredV1": (ctypes.c_uint32, [ctypes.c_uint32]),
    }
    for name, (result, arguments) in signatures.items():
        function = getattr(bridge, name)
        function.restype = result
        function.argtypes = arguments
        check(bool(function), f"Missing ABI export {name}")

    check(bridge.DE_ApiVersion() == 2, "Additive diagnostic exports retain bridge ABI2")
    check(bridge.DE_CoreRenderApiVersionV2() == 2, "Explicit renderer routes have a separate API2 protocol")
    check(bridge.DE_CoreRenderApiVersionV3() == 3, "Read-only COM queries require a separate API3 protocol")
    check(bridge.DE_CoreRenderApiVersionV4() == 4, "Presenter classification requires a separate additive API4 protocol")
    check(bridge.DE_CoreRenderApiVersionV5() == 5, "Scoped Present association requires a separate additive API5 protocol")
    check(bridge.DE_CoreRenderApiVersionV6() == 6, "Native dispatch has a distinct API6 protocol without reinterpreting API5")
    check(bridge.DE_CoreGuiStartupApiVersion() == 1, "Explicit GUI startup uses a separate API1 without reusing the API6 wire")
    check(bridge.DE_CoreGuiSurfaceApiVersion() == 1, "MTA-owned child surface has a separate API1/96 without altering the GUI64 or API6 wires")
    check(getattr(bridge, "DE_CoreStartupRun", None) is None, "Unsafe synchronous startup export must be absent")
    # A regular Python executable must never masquerade as the verified GTA host
    # or obtain engine access merely by loading this DLL and resolving its ABI.
    check(bridge.DE_BindRuntime() == 0, "Wrong executable must reject runtime binding")
    # Runtime ownership is additive, but resolving its exports in Python must
    # never bypass the real game-image/owner gate or manufacture a Core cache.
    check(bridge.DE_FrontendRuntimeApiVersionV1() == 1, "Retained frontend uses its separate API1")
    check(bridge.DE_FrontendRuntimeStartV1() == 0, "Wrong host cannot start a retained MTA runtime")
    check(bridge.DE_FrontendRuntimePollV1() == -1, "Wrong host has no retained worker completion")
    check(bridge.DE_FrontendRuntimeCaptureV1() == 0, "Wrong host cannot capture runtime ownership")
    check(bridge.DE_LocalInputRuntimeApiVersionV1() == 1, "Local input uses an additive API1")
    check(bridge.DE_LocalInputRuntimeStartV1() == 0, "Wrong host cannot start configured local input")
    check(bridge.DE_LocalInputRuntimeCaptureV1() == 0, "Wrong host has no local-input owner snapshot")
    check(bridge.DE_LocalPlayerPublishV1(1, 1, 42, 0, *([0] * 7)) == 0,
          "Wrong host cannot submit a local player to the Core worker")
    check(all(bridge.DE_NativeLocalPlayerGenerationV1(field) == 0 for field in (0, 1, 0xffffffff)),
          "An unopened host has neither a generation nor a retirement signal")
    check(all(bridge.DE_LocalPlayerDeliveredV1(generation) == 0 for generation in (0, 1, 0xffffffff)),
          "An unopened host must not acknowledge samples")
    for component in (*range(32), 32, 0xFFFFFFFF):
        check(bridge.DE_LocalInputRuntimeReadV1(component) == 0,
              "Wrong host cannot manufacture a local-input publication")
    for command in (0, 1, 2, 3, 0xFFFFFFFF):
        check(bridge.DE_FrontendRuntimeCommandV1(1, 1, command) == 0,
              "Wrong host cannot create a retained runtime command")
    for generation in (0, 1, 0xFFFFFFFF):
        check(bridge.DE_FrontendRuntimeHeartbeatV1(generation) == 0,
              "Wrong host cannot renew a retained runtime lease")
    for component in (*range(416), 416, 0xFFFFFFFF):
        check(bridge.DE_FrontendRuntimeReadV1(component) == 0,
              "Wrong host cannot manufacture a runtime416 publication")
    # The startup diagnostic loads the real adjacent Core only in its verified
    # owning game runtime. A rejected host must retain an empty cache and must
    # not load Core merely because all diagnostic exports can be resolved.
    for name in ("core.dll", "game_de.dll"):
        check(not kernel32.GetModuleHandleW(name), f"Rejected host starts without {name}")
    check(bridge.DE_CoreStartupBegin() == 0, "Wrong executable cannot begin Core startup")
    check(bridge.DE_CoreInputBegin() == 0, "Wrong executable cannot begin configured Core input")
    check(bridge.DE_CoreInputCapture() == 0, "Rejected host cannot freeze an input sample")
    check(bridge.DE_CoreMovementBegin() == 0, "Wrong executable cannot start Core-owned input writes")
    check(bridge.DE_CoreMovementCapture() == 0, "Rejected host cannot freeze Core movement metrics")
    check(bridge.DE_CoreRenderBegin() == 0, "Wrong executable cannot start a native render observation")
    check(bridge.DE_CoreRenderCapture() == 0, "Rejected host cannot freeze render evidence")
    check(bridge.DE_CoreGuiStartupBegin() == 0, "Wrong executable cannot request MTA-owned GUI startup or device capture")
    check(bridge.DE_CoreGuiStartupCapture() == 0, "Rejected host cannot freeze GUI workload evidence")
    for component in (*range(64), 64, 0xFFFFFFFF):
        check(bridge.DE_CoreGuiStartupRead(component) == 0, "Rejected host cannot manufacture the independent GUI64 state")
    check(bridge.DE_CoreGuiSurfaceBegin() == 0, "Wrong executable cannot request a GUI child surface or device-window handoff")
    check(bridge.DE_CoreGuiSurfaceCapture() == 0, "Rejected host cannot freeze GUI surface evidence")
    for component in (*range(96), 96, 0xFFFFFFFF):
        check(bridge.DE_CoreGuiSurfaceRead(component) == 0, "Rejected host cannot manufacture the independent surface96 state")
    for route in (0, 1, 2, 3, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderBeginV2(route) == 0, "Wrong executable cannot start any explicit renderer route")
        check(bridge.DE_CoreRenderBeginV3(route) == 0, "Wrong executable cannot acquire a GPU ownership query lease")
        check(bridge.DE_CoreRenderBeginV4(route) == 0, "Wrong executable cannot acquire a custom-present classification lease")
        check(bridge.DE_CoreRenderBeginV5(route) == 0, "Wrong executable cannot acquire scoped Present observation")
        check(bridge.DE_CoreRenderBeginV6(route) == 0, "Wrong executable cannot patch native Present dispatch")
    check(bridge.DE_CoreRenderCaptureV6() == 0, "Rejected host cannot freeze native dispatch evidence")
    for component in (*range(136), 136, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV6(component) == 0, "Rejected host cannot manufacture either API6 observation tail")
    check(bridge.DE_CoreRenderCaptureV5() == 0, "Rejected host cannot freeze scoped Present associations")
    for component in range(111):
        check(bridge.DE_CoreRenderReadV5(component) == 0, "Rejected host cannot manufacture API5 evidence")
    check(bridge.DE_CoreRenderCaptureV4() == 0, "Rejected host cannot freeze custom-present classifications")
    for component in (*range(84), 84, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV4(component) == 0, "Rejected host cannot manufacture static presenter policies")
    check(bridge.DE_CoreRenderCaptureV3() == 0, "Rejected host cannot freeze GPU metadata")
    for component in (*range(80), 80, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV3(component) == 0, "Rejected host cannot manufacture GPU ownership metadata")
    check(bridge.DE_CoreRenderCaptureV2() == 0, "Rejected host cannot freeze API2 render evidence")
    for component in (*range(44), 44, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV2(component) == 0, "Rejected host cannot manufacture API2 render evidence")
    for component in (*range(40), 40, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderRead(component) == 0, "Rejected host cannot manufacture render evidence")
    for component in (*range(96), 96, 0xFFFFFFFF):
        check(bridge.DE_CoreMovementRead(component) == 0, "Rejected host cannot manufacture Core movement evidence")
    for component in (*range(64), 64, 0xFFFFFFFF):
        check(bridge.DE_CoreInputRead(component) == 0, "Rejected host cannot manufacture configured input")
    check(bridge.DE_CoreStartupPoll() == -1, "Rejected startup cannot publish a worker status")
    check(bridge.DE_CoreStartupCancel() == 0, "Rejected startup cannot acquire worker cancellation ownership")
    for component in (*range(19), 19, 0xFFFFFFFF):
        check(bridge.DE_CoreStartupRead(component) == 0, "Rejected startup cannot manufacture cached diagnostics")
    check(bridge.DE_CoreStartupBegin() == 0, "Repeated rejected startup remains unavailable")
    check(bridge.DE_CoreStartupPoll() == -1, "Repeated rejection never manufactures terminal completion")
    for name in ("core.dll", "game_de.dll"):
        check(not kernel32.GetModuleHandleW(name), f"Rejected startup cannot load {name}")
    for name, handle in renderer_before.items():
        check(kernel32.GetModuleHandleW(name) == handle, f"Rejected startup cannot load legacy renderer {name}")
    check(bridge.DE_NativePadBind() == 0, "Native binding requires the owning runtime")
    check(bridge.DE_NativePadCapture() == 0, "Unbound native capture must fail")
    check(bridge.DE_MtaMovementBegin() == 0, "Wrong executable cannot activate movement writes")
    check(bridge.DE_MtaMovementCapture() == 0, "Rejected trial cannot manufacture native metrics")
    for phase in (0, 1, 2, 3, 4, 0xFFFFFFFF):
        check(bridge.DE_MtaMovementSubmit(phase) == 0, "Unbound action submission must fail")
    for component in (*range(12), 12, 0xFFFFFFFF):
        check(bridge.DE_MtaMovementRead(component) == 0, "Unbound movement metrics remain unavailable")
    check(bridge.DE_MtaMovementEnd() == 1, "Unstarted trial cleanup is idempotent")
    check(bridge.DE_MtaMovementEnd() == 1, "Repeated unstarted cleanup is idempotent")
    for pad in (0, 1, 2, 0xFFFFFFFF):
        for which in (0, 1, 2, 0xFFFFFFFF):
            for index in (0, 16, 23, 24, 0xFFFFFFFF):
                check(bridge.DE_NativePadRead(pad, which, index) == 0, "Unbound component read must remain unavailable")
    # Every raw source and the range boundary remain unavailable after rejected
    # binding/capture; loading the bridge cannot manufacture an input snapshot.
    device_indices = (*range(127), 127, 128, 0xFFFFFFFF)
    for index in device_indices:
        check(bridge.DE_NativeDeviceRead(index) == 0, "Unbound or invalid device source must remain unavailable")
    bridge.DE_NativePadReset()
    bridge.DE_Disconnect()
    check(bridge.DE_LocalInputRuntimeStartV1() == 0, "Cleanup cannot authorize local input")
    check(bridge.DE_LocalInputRuntimeCaptureV1() == 0, "Cleanup cannot manufacture local-input evidence")
    for component in (*range(32), 32, 0xFFFFFFFF):
        check(bridge.DE_LocalInputRuntimeReadV1(component) == 0, "Cleanup cannot retain local-input evidence")
    check(bridge.DE_CoreRenderBeginV6(2) == 0, "Cleanup cannot authorize native dispatch")
    check(bridge.DE_CoreRenderCaptureV6() == 0, "Cleanup cannot manufacture native dispatch evidence")
    for component in (*range(136), 136, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV6(component) == 0, "Cleanup cannot retain either API6 observation tail")
    check(bridge.DE_CoreRenderBegin() == 0, "Cleanup cannot authorize native render observation")
    check(bridge.DE_CoreRenderCapture() == 0, "Cleanup cannot manufacture render evidence")
    check(bridge.DE_CoreRenderBeginV2(2) == 0, "Cleanup cannot authorize the explicit D3D12 route")
    check(bridge.DE_CoreRenderCaptureV2() == 0, "Cleanup cannot manufacture API2 evidence")
    check(bridge.DE_CoreRenderBeginV3(2) == 0, "Cleanup cannot authorize GPU ownership queries")
    check(bridge.DE_CoreRenderCaptureV3() == 0, "Cleanup cannot manufacture GPU metadata")
    check(bridge.DE_CoreRenderBeginV5(2) == 0, "Cleanup cannot authorize scoped Present observation")
    check(bridge.DE_CoreRenderCaptureV5() == 0, "Cleanup cannot manufacture scoped Present evidence")
    for component in range(111):
        check(bridge.DE_CoreRenderReadV5(component) == 0, "Cleanup cannot retain API5 evidence")
    check(bridge.DE_CoreRenderBeginV4(2) == 0, "Cleanup cannot authorize custom-present classification")
    check(bridge.DE_CoreRenderCaptureV4() == 0, "Cleanup cannot manufacture custom-present classifications")
    for component in (*range(84), 84, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV4(component) == 0, "Cleanup cannot retain custom-present classification evidence")
    for component in (*range(80), 80, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV3(component) == 0, "Cleanup cannot retain GPU ownership evidence")
    for component in (*range(44), 44, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderReadV2(component) == 0, "Cleanup cannot retain API2 render evidence")
    for component in (*range(40), 40, 0xFFFFFFFF):
        check(bridge.DE_CoreRenderRead(component) == 0, "Cleanup cannot retain render evidence")
    check(bridge.DE_CoreInputBegin() == 0, "Cleanup cannot authorize configured Core input")
    check(bridge.DE_CoreInputCapture() == 0, "Cleanup cannot manufacture configured input coverage")
    for component in (*range(64), 64, 0xFFFFFFFF):
        check(bridge.DE_CoreInputRead(component) == 0, "Cleanup cannot retain configured input coverage")
    check(bridge.DE_CoreStartupBegin() == 0, "Cleanup cannot authorize Core startup")
    check(bridge.DE_CoreStartupCancel() == 0, "Cleanup cannot create cancellation ownership")
    check(bridge.DE_CoreStartupPoll() == -1, "Cleanup cannot create worker completion")
    for component in (*range(19), 19, 0xFFFFFFFF):
        check(bridge.DE_CoreStartupRead(component) == 0, "Cleanup cannot retain or create startup diagnostics")
    for name in ("core.dll", "game_de.dll"):
        check(not kernel32.GetModuleHandleW(name), f"Cleanup cannot load {name}")
    check(bridge.DE_NativePadCapture() == 0, "Cleanup cannot create a native binding")
    for index in device_indices:
        check(bridge.DE_NativeDeviceRead(index) == 0, "Cleanup cannot retain or create raw device coverage")
    check(bridge.DE_ControllerCurrentMask() == 0, "Native diagnostics must not invent canonical controller coverage")
    print(f"Passed {checks} native pad bridge ABI checks")


if __name__ == "__main__":
    main()
