// SPDX-License-Identifier: GPL-3.0-or-later
import { MODE, ONLINE_ACTIVATION, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK, INPUT_REFERENCE, MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE, MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_ROUTE, MTA_CORE_RENDER_GPU_REFERENCE, MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE, MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE, MTA_CORE_GUI_FRONTEND_REFERENCE, MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE, MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE, MTA_CORE_PERSISTENT_FRONTEND, MTA_CORE_FRONTEND_RUNTIME, MTA_CORE_FRONTEND_NATIVE_HOST, MTA_CORE_FRONTEND_BINDING_PERSISTENCE, MTA_CORE_CLOCK_REFERENCE, MTA_CORE_CLOCK_SET_REFERENCE, MTA_CORE_APPLICATION_FRAME_REFERENCE, MTA_CORE_STARTUP_OBSERVATION_REFERENCE } from './config.mjs';
import { AdapterController, NativeGaitReferenceController, NativeInputReferenceController, PlayerControlLease } from './controller.mjs';
import { MtaNativePadReferenceController } from './native-pad-reference.mjs';
import { MtaNativeMovementTrialController } from './native-movement-trial.mjs';

let controller = null;
let phase = 'entry';
const emit = event => log(JSON.stringify(event));
const enterPhase = value => { phase = value; emit({ event: 'adapter_phase', phase, mode: MODE }); };

function runAdapter() {
    emit({ event: 'adapter_phase', phase, mode: MODE, host: HOST, cleo: String(CLEO.version),
        host_version: String(CLEO.hostVersion), definitions: String(CLEO.apiVersion) });
    if (!['diagnostic', 'smoke', 'online'].includes(MODE)) throw new Error('Unknown adapter mode');
    // This observation shares native transaction ownership with the clock but
    // has its own report. It must not inherit another input/render workload.
    if (typeof MTA_CORE_STARTUP_OBSERVATION_REFERENCE !== 'boolean' ||
        (MTA_CORE_STARTUP_OBSERVATION_REFERENCE && (MODE !== 'smoke' || [GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK, INPUT_REFERENCE,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE,
            MTA_CORE_GUI_FRONTEND_REFERENCE, MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE, MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE,
            MTA_CORE_PERSISTENT_FRONTEND, MTA_CORE_FRONTEND_RUNTIME, MTA_CORE_CLOCK_REFERENCE,
            MTA_CORE_CLOCK_SET_REFERENCE, MTA_CORE_APPLICATION_FRAME_REFERENCE].some(Boolean))))
        throw new Error('MTA startup prerequisite observation requires separate opt-in Smoke mode');
    // This observation shares native transaction ownership with the clock but
    // has its own report. It must not inherit another input/render workload.
    if (typeof MTA_CORE_APPLICATION_FRAME_REFERENCE !== 'boolean' ||
        (MTA_CORE_APPLICATION_FRAME_REFERENCE && (MODE !== 'smoke' || [GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK, INPUT_REFERENCE,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE,
            MTA_CORE_GUI_FRONTEND_REFERENCE, MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE, MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE,
            MTA_CORE_PERSISTENT_FRONTEND, MTA_CORE_FRONTEND_RUNTIME, MTA_CORE_CLOCK_REFERENCE,
            MTA_CORE_CLOCK_SET_REFERENCE, MTA_CORE_STARTUP_OBSERVATION_REFERENCE].some(Boolean))))
        throw new Error('MTA application-frame observation requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_FRONTEND_BINDING_PERSISTENCE !== 'boolean' ||
        (MTA_CORE_FRONTEND_BINDING_PERSISTENCE && !MTA_CORE_FRONTEND_RUNTIME))
        throw new Error('Saved MTA movement bindings require the retained frontend runtime');
    if (typeof MTA_CORE_FRONTEND_NATIVE_HOST !== 'boolean' || (MTA_CORE_FRONTEND_NATIVE_HOST && !MTA_CORE_FRONTEND_RUNTIME))
        throw new Error('Native MTA startup requires the retained frontend runtime');
    // This session selection owns Core/configuration across independently
    // retired views. It must never inherit another native trial's lifetime.
    if (typeof MTA_CORE_FRONTEND_RUNTIME !== 'boolean' ||
        (MTA_CORE_FRONTEND_RUNTIME && (MODE !== 'smoke' || [GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK, INPUT_REFERENCE,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE,
            MTA_CORE_GUI_FRONTEND_REFERENCE, MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE, MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE,
            MTA_CORE_PERSISTENT_FRONTEND, MTA_CORE_CLOCK_REFERENCE, MTA_CORE_CLOCK_SET_REFERENCE].some(Boolean))))
        throw new Error('MTA frontend runtime requires separate opt-in Smoke mode');
    // Set is a separate mutation recipe. Neither an older Read selection nor
    // ownership of the same backend files can implicitly authorize it.
    if (typeof MTA_CORE_CLOCK_SET_REFERENCE !== 'boolean' ||
        (MTA_CORE_CLOCK_SET_REFERENCE && (MODE !== 'smoke' || [MTA_CORE_CLOCK_REFERENCE, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK,
            INPUT_REFERENCE, MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE,
            MTA_CORE_INPUT_REFERENCE, MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE, MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE,
            MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE, MTA_CORE_GUI_FRONTEND_REFERENCE,
            MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE, MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE, MTA_CORE_PERSISTENT_FRONTEND].some(Boolean))))
        throw new Error('MTA Core clock Set reference requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_CLOCK_REFERENCE !== 'boolean' ||
        (MTA_CORE_CLOCK_REFERENCE && (MODE !== 'smoke' || [GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK, INPUT_REFERENCE, MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE, MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE, MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE, MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE, MTA_CORE_GUI_FRONTEND_REFERENCE, MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE, MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE, MTA_CORE_PERSISTENT_FRONTEND].some(Boolean))))
        throw new Error('MTA Core clock reference requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_PERSISTENT_FRONTEND !== 'boolean' ||
        (MTA_CORE_PERSISTENT_FRONTEND && (MODE !== 'smoke' || [INPUT_REFERENCE, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE,
            MTA_CORE_GUI_FRONTEND_REFERENCE, MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE, MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE].some(Boolean))))
        throw new Error('MTA persistent frontend requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE !== 'boolean' ||
        (MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE && (MODE !== 'smoke' || [INPUT_REFERENCE, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE,
            MTA_CORE_GUI_FRONTEND_REFERENCE, MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE].some(Boolean))))
        throw new Error('MTA Core frontend startup requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE !== 'boolean' ||
        (MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE && (MODE !== 'smoke' || [INPUT_REFERENCE, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE,
            MTA_CORE_GUI_FRONTEND_REFERENCE].some(Boolean))))
        throw new Error('MTA Core frontend input requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_GUI_FRONTEND_REFERENCE !== 'boolean' ||
        (MTA_CORE_GUI_FRONTEND_REFERENCE && (MODE !== 'smoke' || [INPUT_REFERENCE, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE].some(Boolean))))
        throw new Error('MTA Core GUI frontend requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_GUI_STARTUP_REFERENCE !== 'boolean' ||
        (MTA_CORE_GUI_STARTUP_REFERENCE && (MODE !== 'smoke' || [INPUT_REFERENCE, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_SURFACE_REFERENCE].some(Boolean))))
        throw new Error('MTA Core GUI startup requires separate opt-in Smoke mode');
    // A child composition surface is a separate Core-owned workload. It must
    // never inherit offscreen startup, input writes, or a native render trial.
    if (typeof MTA_CORE_GUI_SURFACE_REFERENCE !== 'boolean' ||
        (MTA_CORE_GUI_SURFACE_REFERENCE && (MODE !== 'smoke' || [INPUT_REFERENCE, GAIT_REFERENCE, GAIT_RATE, GAIT_ROOT_LOCK,
            MTA_NATIVE_PAD_REFERENCE, MTA_NATIVE_MOVEMENT_TRIAL, MTA_CORE_STARTUP_REFERENCE, MTA_CORE_INPUT_REFERENCE,
            MTA_CORE_MOVEMENT_REFERENCE, MTA_CORE_RENDER_REFERENCE, MTA_CORE_RENDER_GPU_REFERENCE,
            MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE, MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE,
            MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE, MTA_CORE_GUI_STARTUP_REFERENCE].some(Boolean))))
        throw new Error('MTA Core GUI surface requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_RENDER_REFERENCE !== 'boolean' ||
        (MTA_CORE_RENDER_REFERENCE && (MODE !== 'smoke' || INPUT_REFERENCE || GAIT_REFERENCE || GAIT_RATE || GAIT_ROOT_LOCK ||
            MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE || MTA_CORE_MOVEMENT_REFERENCE)))
        throw new Error('MTA Core renderer observation requires separate opt-in Smoke mode');
    if (MTA_CORE_RENDER_REFERENCE && !['d3d11', 'd3d12'].includes(MTA_CORE_RENDER_ROUTE))
        throw new Error('MTA Core renderer observation requires an explicit supported route');
    if (typeof MTA_CORE_RENDER_GPU_REFERENCE !== 'boolean' ||
        (MTA_CORE_RENDER_GPU_REFERENCE && (!MTA_CORE_RENDER_REFERENCE || MTA_CORE_RENDER_ROUTE !== 'd3d12')))
        throw new Error('GPU ownership queries require explicit D3D12 Core renderer observation');
    if (typeof MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE !== 'boolean' ||
        (MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE && (!MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE || !MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE ||
            !MTA_CORE_RENDER_GPU_REFERENCE || !MTA_CORE_RENDER_REFERENCE || MTA_CORE_RENDER_ROUTE !== 'd3d12')))
        throw new Error('Native-dispatch observation requires explicit D3D12 Core GPU, custom-present and frame-boundary observation');
    if (typeof MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE !== 'boolean' ||
        (MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE && (!MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE || !MTA_CORE_RENDER_GPU_REFERENCE ||
            !MTA_CORE_RENDER_REFERENCE || MTA_CORE_RENDER_ROUTE !== 'd3d12')))
        throw new Error('Frame-boundary observation requires explicit D3D12 Core GPU and custom-present observation');
    if (typeof MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE !== 'boolean' ||
        (MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE && (!MTA_CORE_RENDER_GPU_REFERENCE || !MTA_CORE_RENDER_REFERENCE || MTA_CORE_RENDER_ROUTE !== 'd3d12')))
        throw new Error('Custom-present recognition requires explicit D3D12 Core GPU observation');
    if (typeof MTA_CORE_MOVEMENT_REFERENCE !== 'boolean' ||
        (MTA_CORE_MOVEMENT_REFERENCE && (MODE !== 'smoke' || INPUT_REFERENCE || GAIT_REFERENCE || GAIT_RATE || GAIT_ROOT_LOCK ||
            MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE)))
        throw new Error('MTA Core configured movement reference requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_INPUT_REFERENCE !== 'boolean' ||
        (MTA_CORE_INPUT_REFERENCE && (MODE !== 'smoke' || INPUT_REFERENCE || GAIT_REFERENCE || GAIT_RATE || GAIT_ROOT_LOCK ||
            MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE)))
        throw new Error('MTA Core configured input reference requires separate opt-in Smoke mode');
    if (typeof INPUT_REFERENCE !== 'boolean' || (INPUT_REFERENCE && (MODE !== 'smoke' || GAIT_REFERENCE)))
        throw new Error('Native input reference requires opt-in Smoke mode without gait reference');
    if (typeof MTA_NATIVE_PAD_REFERENCE !== 'boolean' ||
        (MTA_NATIVE_PAD_REFERENCE && (MODE !== 'smoke' || INPUT_REFERENCE || GAIT_REFERENCE)))
        throw new Error('MTA native pad reference requires separate opt-in Smoke mode');
    if (typeof MTA_NATIVE_MOVEMENT_TRIAL !== 'boolean' ||
        (MTA_NATIVE_MOVEMENT_TRIAL && (MODE !== 'smoke' || INPUT_REFERENCE || GAIT_REFERENCE || MTA_NATIVE_PAD_REFERENCE)))
        throw new Error('MTA native movement trial requires separate opt-in Smoke mode');
    if (typeof MTA_CORE_STARTUP_REFERENCE !== 'boolean' ||
        (MTA_CORE_STARTUP_REFERENCE && (MODE !== 'smoke' || INPUT_REFERENCE || GAIT_REFERENCE || MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL)))
        throw new Error('MTA Core startup reference requires separate opt-in Smoke mode');
    if (MODE === 'diagnostic') {
        // Keep the installed loader/runtime available while separating its
        // startup from our DLL, FFI, player reads and transport. This finite
        // entry can provide evidence without repeating a gameplay probe.
        phase = 'diagnostic_complete';
        emit({ event: 'adapter_diagnostic_complete', phase, mode: MODE, bridge_loaded: false,
            game_adapter_active: false, network_active: false });
        return;
    }
    if (typeof GAIT_REFERENCE !== 'boolean' || (GAIT_REFERENCE && MODE !== 'smoke'))
        throw new Error('Native gait reference requires opt-in Smoke mode');
    if (typeof GAIT_RATE !== 'boolean' || (GAIT_RATE && MODE !== 'online'))
        throw new Error('Matched gait rate requires opt-in Online mode');
    if (typeof GAIT_ROOT_LOCK !== 'boolean' || (GAIT_ROOT_LOCK && MODE !== 'online'))
        throw new Error('Animation root lock requires opt-in Online mode');
    if (HOST !== 'sa_unreal') throw new Error('This adapter requires the San Andreas Definitive Edition host');
    const runtimeVersion = String(CLEO.version).split(/[.-]/).map(Number);
    if (runtimeVersion.length < 3 || !runtimeVersion.slice(0, 3).every(value => Number.isInteger(value) && value >= 0) || runtimeVersion[0] < 1 ||
        (runtimeVersion[0] === 1 && (runtimeVersion[1] < 5 || (runtimeVersion[1] === 5 && runtimeVersion[2] < 1))))
        throw new Error('CLEO Redux 1.5.1 or newer is required');
    // The runtime documents a version object, but a numeric binding can omit
    // trailing zeros (0.500 becomes 0.5). Compare the API revision numerically
    // rather than misreading that shortened value as revision five.
    const definitionVersion = Number(String(CLEO.apiVersion));
    if (!Number.isFinite(definitionVersion) || definitionVersion < 0.493 || definitionVersion >= 1)
        throw new Error('SA Unreal API definitions 0.493 or newer are required');
    // These untested input/velocity bindings come from the pinned 0.500 API.
    // Reject older definitions before activation reads, DLL access, or CJ reads.
    if ((INPUT_REFERENCE || MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE || MTA_CORE_MOVEMENT_REFERENCE || MTA_CORE_RENDER_REFERENCE || MTA_CORE_GUI_STARTUP_REFERENCE || MTA_CORE_GUI_SURFACE_REFERENCE || MTA_CORE_GUI_FRONTEND_REFERENCE || MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE || MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || MTA_CORE_PERSISTENT_FRONTEND || MTA_CORE_FRONTEND_RUNTIME || MTA_CORE_CLOCK_REFERENCE || MTA_CORE_CLOCK_SET_REFERENCE || MTA_CORE_APPLICATION_FRAME_REFERENCE || MTA_CORE_STARTUP_OBSERVATION_REFERENCE) && definitionVersion < 0.500)
        throw new Error('Native input reference requires SA Unreal API definitions 0.500 or newer');

    if (MTA_CORE_FRONTEND_NATIVE_HOST) {
        emit({ event: 'adapter_native_frontend_host_selected', mode: MODE,
            binding_persistence: MTA_CORE_FRONTEND_BINDING_PERSISTENCE, network_active: false, full_mta_ready: false });
        wait(0);
        const { bind } = openBridge();
        const current = bind('DE_NativeLocalPlayerGenerationV1', 'X64U32');
        let generation = 0, publish = null;
        while (true) {
            const next = current(0);
            if (!Number.isInteger(next) || next < 0 || next > 0xffffffff) throw new Error('Invalid native player session');
            if (!next && current(1)) return;
            if (next && next !== generation) {
                generation = next;
                publish = localPlayerPublisher(bind);
            }
            if (next) publish(generation);
            wait(50);
        }
    }

    const stopKey = 'Ctrl+Shift+End';
    // This separately validated read-only mode must also observe the native
    // frontend before CJ exists. The backend still qualifies its exact image
    // and natural callback; every other trial retains its player-readiness gate.
    const playerRequiredForActivation = !MTA_CORE_STARTUP_OBSERVATION_REFERENCE;
    // Home opens the Rockstar console on the tested build and interrupts this
    // read-only observation, so the input reference needs its own shortcut.
    const activateKey = (INPUT_REFERENCE || MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE || MTA_CORE_MOVEMENT_REFERENCE || MTA_CORE_RENDER_REFERENCE || MTA_CORE_GUI_STARTUP_REFERENCE || MTA_CORE_GUI_SURFACE_REFERENCE || MTA_CORE_GUI_FRONTEND_REFERENCE || MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE || MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || MTA_CORE_PERSISTENT_FRONTEND || MTA_CORE_FRONTEND_RUNTIME || MTA_CORE_CLOCK_REFERENCE || MTA_CORE_CLOCK_SET_REFERENCE || MTA_CORE_APPLICATION_FRAME_REFERENCE || MTA_CORE_STARTUP_OBSERVATION_REFERENCE) ? 'Ctrl+Shift+F9' : 'Ctrl+Shift+Home';
    const chordHeld = keys => keys.every(key => native('IS_KEY_PRESSED', key));
    // A positive game-time wait may not resume at the native frontend. This
    // read-only mode yields a frame instead; receipts distinguish resumed
    // script ticks from chord delivery without claiming that cause is proved.
    let startupActivationAt = null, startupActivationLoggedAt = null, startupActivationTicks = 0;
    let startupActivationHeld = null, startupActivationChanges = 0;
    const startupActivationKeys = stage => {
        const at = Date.now();
        if (!Number.isSafeInteger(at) || at < 0 || startupActivationAt !== null && at < startupActivationAt)
            throw new Error('Invalid startup observation activation clock');
        startupActivationAt = at;
        // Bits 0..3 are Ctrl, Shift, F9 and End only. Coalesce changes under
        // one shared arming/release rate limit, including unchanged heartbeats.
        const held = [17, 16, 120, 35].reduce((mask, key, bit) =>
            mask | (native('IS_KEY_PRESSED', key) ? 1 << bit : 0), 0);
        if (startupActivationHeld !== null) startupActivationChanges |= startupActivationHeld ^ held;
        startupActivationHeld = held;
        if (!Number.isSafeInteger(++startupActivationTicks))
            throw new Error('Invalid startup observation activation tick count');
        if (startupActivationLoggedAt === null || at - startupActivationLoggedAt >= 1000) {
            emit({ event: 'adapter_startup_observation_activation_tick', schema: 'adapter_startup_observation_activation_v1',
                stage, at_ms: at, ticks: startupActivationTicks, held_mask: held, changed_mask: startupActivationChanges });
            startupActivationLoggedAt = at;
            startupActivationChanges = 0;
        }
        return held;
    };
    if (MODE === 'online' || GAIT_REFERENCE || INPUT_REFERENCE || MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE || MTA_CORE_MOVEMENT_REFERENCE || MTA_CORE_RENDER_REFERENCE || MTA_CORE_GUI_STARTUP_REFERENCE || MTA_CORE_GUI_SURFACE_REFERENCE || MTA_CORE_GUI_FRONTEND_REFERENCE || MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE || MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || MTA_CORE_PERSISTENT_FRONTEND || MTA_CORE_FRONTEND_RUNTIME || MTA_CORE_CLOCK_REFERENCE || MTA_CORE_CLOCK_SET_REFERENCE || MTA_CORE_APPLICATION_FRAME_REFERENCE || MTA_CORE_STARTUP_OBSERVATION_REFERENCE) {
        if (MODE === 'online' && !['manual', 'automatic'].includes(ONLINE_ACTIVATION))
            throw new Error('Unknown online activation mode');
        // The reference changes one owned NPC, so even an automatic Online
        // preference cannot start this separate experiment during save loading.
        if (GAIT_REFERENCE || INPUT_REFERENCE || MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE || MTA_CORE_MOVEMENT_REFERENCE || MTA_CORE_RENDER_REFERENCE || MTA_CORE_GUI_STARTUP_REFERENCE || MTA_CORE_GUI_SURFACE_REFERENCE || MTA_CORE_GUI_FRONTEND_REFERENCE || MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE || MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || MTA_CORE_PERSISTENT_FRONTEND || MTA_CORE_FRONTEND_RUNTIME || MTA_CORE_CLOCK_REFERENCE || MTA_CORE_CLOCK_SET_REFERENCE || MTA_CORE_APPLICATION_FRAME_REFERENCE || MTA_CORE_STARTUP_OBSERVATION_REFERENCE || ONLINE_ACTIVATION === 'manual') {
            // Startup freezes have also occurred before this script enters.
            // Waiting here cannot prevent those loader failures, but it gives
            // a usable game session a separate, observable boundary before
            // our DLL, player reads, transport and remote-ped work begin.
            enterPhase('awaiting_activation');
            emit({ event: 'adapter_armed', mode: MODE, activate_key: activateKey, stop_key: stopKey,
                bridge_loaded: false, game_adapter_active: false, network_active: false });
            while (true) {
                // Stop takes priority if both chords are held. Read held keys
                // together on every tick rather than accumulating presses.
                const startupKeys = MTA_CORE_STARTUP_OBSERVATION_REFERENCE ? startupActivationKeys('arming') : null;
                if (startupKeys !== null ? (startupKeys & 11) === 11 : chordHeld([17, 16, 35])) {
                    emit({ event: 'adapter_activation_cancelled', reason: stopKey, mode: MODE,
                        bridge_loaded: false, game_adapter_active: false, network_active: false });
                    return;
                }
                if ((startupKeys !== null ? (startupKeys & 7) === 7 : chordHeld([17, 16, (INPUT_REFERENCE || MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE || MTA_CORE_MOVEMENT_REFERENCE || MTA_CORE_RENDER_REFERENCE || MTA_CORE_GUI_STARTUP_REFERENCE || MTA_CORE_GUI_SURFACE_REFERENCE || MTA_CORE_GUI_FRONTEND_REFERENCE || MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE || MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || MTA_CORE_PERSISTENT_FRONTEND || MTA_CORE_FRONTEND_RUNTIME || MTA_CORE_CLOCK_REFERENCE || MTA_CORE_CLOCK_SET_REFERENCE || MTA_CORE_APPLICATION_FRAME_REFERENCE || MTA_CORE_STARTUP_OBSERVATION_REFERENCE) ? 120 : 36])) && (!playerRequiredForActivation || native('IS_PLAYER_PLAYING', 0))) {
                    emit({ event: 'adapter_activation_requested', mode: MODE, activate_key: activateKey });
                    break;
                }
                wait(MTA_CORE_STARTUP_OBSERVATION_REFERENCE ? 0 : 50);
            }
        }
    }
    if (MTA_NATIVE_PAD_REFERENCE || MTA_NATIVE_MOVEMENT_TRIAL || MTA_CORE_STARTUP_REFERENCE || MTA_CORE_INPUT_REFERENCE || MTA_CORE_MOVEMENT_REFERENCE || MTA_CORE_RENDER_REFERENCE || MTA_CORE_GUI_STARTUP_REFERENCE || MTA_CORE_GUI_SURFACE_REFERENCE || MTA_CORE_GUI_FRONTEND_REFERENCE || MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE || MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || MTA_CORE_PERSISTENT_FRONTEND || MTA_CORE_FRONTEND_RUNTIME || MTA_CORE_CLOCK_REFERENCE || MTA_CORE_CLOCK_SET_REFERENCE || MTA_CORE_APPLICATION_FRAME_REFERENCE || MTA_CORE_STARTUP_OBSERVATION_REFERENCE) {
        // Holding the activation modifiers contaminated the prior source-state
        // window. Begin DLL access and the recorder only after their release,
        // while keeping cancellation and a finite pre-binding deadline.
        enterPhase('awaiting_activation_release');
        const releaseStartedAt = Date.now();
        if (!Number.isSafeInteger(releaseStartedAt) || releaseStartedAt < 0)
            throw new Error('Invalid native source activation release clock');
        let lastReleaseAt = releaseStartedAt;
        while (true) {
            const startupKeys = MTA_CORE_STARTUP_OBSERVATION_REFERENCE ? startupActivationKeys('release') : null;
            if (startupKeys !== null ? (startupKeys & 11) === 11 : chordHeld([17, 16, 35])) {
                emit({ event: 'adapter_activation_cancelled', reason: stopKey, mode: MODE,
                    bridge_loaded: false, game_adapter_active: false, network_active: false });
                return;
            }
            const now = startupKeys !== null ? startupActivationAt : Date.now();
            if (!Number.isSafeInteger(now) || now < lastReleaseAt)
                throw new Error('Invalid native source activation release clock');
            lastReleaseAt = now;
            if (now - releaseStartedAt >= 10000) {
                emit({ event: 'adapter_activation_release_timeout', mode: MODE, activate_key: activateKey,
                    at_ms: now, release_wait_ms: now - releaseStartedAt,
                    bridge_loaded: false, game_adapter_active: false, network_active: false });
                throw new Error('Native source activation release timed out');
            }
            if (playerRequiredForActivation && !native('IS_PLAYER_PLAYING', 0))
                throw new Error('Player readiness lost while waiting for native source activation release');
            const activationReleased = startupKeys !== null ? (startupKeys & 7) === 0
                : [17, 16, 120].map(key => native('IS_KEY_PRESSED', key)).every(held => !held);
            if (activationReleased) {
                emit({ event: 'adapter_activation_released', mode: MODE, activate_key: activateKey,
                    at_ms: now, release_wait_ms: now - releaseStartedAt,
                    bridge_loaded: false, game_adapter_active: false, network_active: false });
                break;
            }
            wait(MTA_CORE_STARTUP_OBSERVATION_REFERENCE ? 0 : 50);
        }
    }
    // These startup-only markers locate the last boundary reached in a
    // recovered log. They do not add per-frame logging or claim that a GPU
    // timeout is caused by whichever phase happens to be last.
    const { library, bind } = openBridge();
    const apiVersion = bind('DE_ApiVersion', 'X64U32');
    const checkBuild = bind('DE_CheckGameBuild');
    const bindRuntime = bind('DE_BindRuntime');
    enterPhase('bridge_abi_check');
    if (apiVersion() !== 2) throw new Error('Bridge ABI version 2 is required');
    enterPhase('game_build_check');
    if (checkBuild() !== 1) throw new Error('The game executable hash is not the verified local build');
    enterPhase('game_build_verified');
    enterPhase('runtime_bind');
    if (bindRuntime() !== 1) throw new Error('CLEO runtime lifecycle binding failed');
    enterPhase('runtime_bound');
    if (MTA_CORE_FRONTEND_RUNTIME) {
        runFrontendRuntime(bind, chordHeld, stopKey, true, MTA_CORE_FRONTEND_BINDING_PERSISTENCE);
        return;
    }
    if (MTA_CORE_CLOCK_SET_REFERENCE) {
        const version = bind('DE_CoreClockSetApiVersion', 'X64U32');
        const begin = bind('DE_CoreClockSetBegin');
        const capture = bind('DE_CoreClockSetCapture');
        const readClock = bind('DE_CoreClockSetRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (version() !== 1) throw new Error('MTA Core clock Set reference API1 is required');
        enterPhase('core_clock_set_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core clock Set reference time');
        emit({ event: 'core_clock_set_reference_started', schema: 'mta_core_clock_set_reference_v1', at_ms: startedAt,
            core_api: 18, budget_ms: 5000, readiness_budget_ms: 10000, field_count: 128,
            network_active: false, input_writes: false, rendering_started: false, controlled_set_requested: true,
            freeze_requested: false, provider_capture_compared_to_initial_read: false });
        if (begin() !== 1) throw new Error('MTA Core clock Set reference worker could not start');
        let terminal = false, stopRequested = false, latest = null, samples = 0, trialError = null;
        let lastAt = startedAt, lastSequence = 0, lastElapsed = 0;
        const captureSample = at => {
            const status = capture();
            if (status !== 0 && status !== 1) throw new Error('Core clock Set capture status unavailable');
            if (!status) return;
            const state = Array.from({ length: 128 }, (_, field) => readClock(field));
            if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff) ||
                state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] || state[12] !== 0 ||
                state[2] < lastSequence || state[3] < lastElapsed || state[85] !== 0 || state.slice(122).some(Boolean))
                throw new Error('Core clock Set publication is invalid');
            if (state[2] === lastSequence) {
                if (!latest || state.some((value, field) => value !== latest[field]))
                    throw new Error('Core clock Set publication changed without a new sequence');
                return;
            }
            if (latest && (state[14] !== latest[14] || state[15] !== latest[15]))
                throw new Error('Core clock Set publication changed generation');
            latest = state; lastSequence = state[2]; lastElapsed = state[3]; ++samples;
            emit({ event: 'core_clock_set_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        // Telemetry rejection is not native retirement. Continue polling and
        // yielding until the same worker acknowledges cleanup or quarantines
        // itself; never abandon its callback context after a copied-state error.
        while (true) {
            try {
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('Core clock Set worker status unavailable');
                terminal = status === 1;
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core clock Set reference time');
                lastAt = at;
                if (!terminal && !stopRequested && (chordHeld([17, 16, 35]) || !native('IS_PLAYER_PLAYING', 0))) {
                    if (cancel() !== 1) throw new Error('Core clock Set cancellation was rejected');
                    stopRequested = true;
                    emit({ event: 'core_clock_set_reference_stop_requested', at_ms: at });
                }
                captureSample(at);
            } catch (error) {
                trialError = trialError || String(error);
                if (!terminal) {
                    try { cancel(); stopRequested = true; } catch (_) {}
                }
            }
            if (terminal) break;
            try { wait(100); }
            catch (error) {
                trialError = trialError || String(error);
                try { cancel(); stopRequested = true; } catch (_) {}
            }
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core clock Set returned invalid unsigned final state');
        const zeroPair = first => latest !== null && latest[first] === 0 && latest[first + 1] === 0;
        const nonzeroPair = first => latest !== null && (latest[first] !== 0 || latest[first + 1] !== 0);
        const nativeClean = latest !== null && latest[43] === 1 && latest[46] === 1 && latest[23] === 1 &&
            [18, 19, 20, 21, 24, 76, 77, 78, 79, 80, 81].every(field => latest[field] === 0) && zeroPair(50);
        const refusalClean = latest !== null && ((latest[86] === 1 && latest[87] === 1 && !latest[8]) ||
            (latest[47] === 1 && latest[44] === 1));
        const cleanupPassed = latest !== null && latest[1] === 2 && latest[5] === 0 && latest[6] === 1 &&
            (nativeClean || refusalClean) && state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[13];
        // These extended values describe the Set acknowledgement and later
        // producer Reads. Terminal common time values are restored provider
        // values, so comparing them with the later initial Read would invent
        // a capture-equality proof that the native interface does not expose.
        const targetValues = (timer, hour, minute, seconds) => {
            const elapsed = (timer - latest[92]) >>> 0;
            return hour === latest[95] && minute >= latest[96] && minute <= latest[96] + Math.floor(elapsed / 1000) + 1 &&
                seconds <= 59 && elapsed <= 6250;
        };
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const passed = !trialError && !stopRequested && cleanupPassed && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && state[16] === 0 && state[17] === 1 && state[18] === 0 &&
            latest[4] === 1 && latest[7] === 0 && latest[8] === 1 && latest[9] === 1 && latest[10] === 1 && latest[11] === 1 &&
            latest[12] === 0 && latest[13] === 1 && latest[16] > 0 && latest[17] > 0 && latest[25] === 0 && latest[26] === 0 &&
            latest[33] === latest[34] && latest[34] === latest[107] + 1 && latest[34] > 1 && latest[83] > 0 &&
            latest[84] >= 5000 && latest[84] <= 5250 && nonzeroPair(54) && nonzeroPair(60) &&
            latest[62] === 1 && latest[63] === 0 && [64, 66, 68, 74].every(zeroPair) &&
            [35, 37, 38, 39, 40, 41, 47, 86, 87, 110, 112, 113].every(field => latest[field] === 0) &&
            [88, 97, 98, 105, 106, 108, 109, 121].every(field => latest[field] === 1) &&
            latest[89] <= 23 && latest[90] <= 59 && latest[91] <= 59 && latest[94] === 1000 &&
            latest[95] === (latest[89] === 12 ? 6 : 12) && latest[96] === 15 &&
            latest[99] === 2 && latest[100] === 0 && latest[119] === 1 && latest[120] === 0 &&
            latest[111] > 0 && latest[114] < 1000 && latest[115] !== latest[101] &&
            targetValues(latest[101], latest[102], latest[103], latest[104]) &&
            targetValues(latest[115], latest[116], latest[117], latest[118]);
        emit({ event: 'core_clock_set_reference_finished', schema: 'mta_core_clock_set_reference_v1', at_ms: lastAt,
            elapsed_ms: lastAt - startedAt, state, clock_state: latest, passed, cleanup_passed: cleanupPassed,
            stop_requested: stopRequested, samples, error: trialError, full_core_ready: state[6] === 1,
            clock_writes: latest !== null && [62, 63, 64, 65, 66, 67, 68, 69, 77, 79, 80, 81].some(field => latest[field] !== 0),
            exactly_one_set_verified: latest !== null && latest[97] === 1 && latest[98] === 1 && latest[109] === 1 &&
                latest[62] === 1 && latest[63] === 0 && latest[110] === 0,
            provider_restoration_verified: latest !== null && latest[108] === 1 && nativeClean,
            provider_capture_compared_to_initial_read: false, freeze_requested: false,
            input_writes: false, rendering_started: false, network_active: false, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core clock Set reference failed; inspect its saved state');
        return;
    }
    if (MTA_CORE_STARTUP_OBSERVATION_REFERENCE) {
        // Native frame callbacks stay inside the MTA adapter owner. Copy only
        // value records here so script scheduling cannot grant engine affinity.
        const version = bind('DE_CoreStartupObservationApiVersion', 'X64U32');
        const begin = bind('DE_CoreStartupObservationBegin');
        const capture = bind('DE_CoreStartupObservationCapture');
        const readFrame = bind('DE_CoreStartupObservationRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (version() !== 1) throw new Error('MTA Core startup observation reference API1 is required');
        enterPhase('core_startup_observation_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core startup observation reference time');
        emit({ event: 'core_startup_observation_reference_started', schema: 'mta_core_startup_observation_reference_v1', at_ms: startedAt,
            core_api: 17, budget_ms: 10000, readiness_budget_ms: 10000, field_count: 192,
            network_active: false, input_writes: false, clock_writes: false, rendering_started: false });
        if (begin() !== 1) throw new Error('MTA Core startup observation reference worker could not start');
        let terminal = false, stopRequested = false, latest = null, samples = 0, trialError = null;
        let lastAt = startedAt, lastSequence = 0, lastElapsed = 0;
        const pair = (state, first) => [state[first], state[first + 1]];
        const pairAtMost = (a, b) => a[1] < b[1] || (a[1] === b[1] && a[0] <= b[0]);
        const startupSchema = state => {
            // Compare uint64 word pairs without losing precision in a script
            // Number. Feature observations and refusals remain separate facts.
            const observations = pair(state, 130), refused = pair(state, 132);
            if (state[129] > 1 || state[146] > 63 || state[147] > 15 ||
                !pairAtMost(observations, pair(state, 98)) || !pairAtMost(pair(state, 98), observations) ||
                !pairAtMost(refused, observations)) return false;
            const successful = [(observations[0] - refused[0]) >>> 0,
                observations[1] - refused[1] - (observations[0] < refused[0] ? 1 : 0)];
            if (![134, 138, 142].every(field => pairAtMost(pair(state, field), successful)) ||
                !pairAtMost(pair(state, 136), pair(state, 134)) || !pairAtMost(pair(state, 140), pair(state, 138)) ||
                !pairAtMost(pair(state, 144), pair(state, 142))) return false;
            const facts = state[146], refusals = state[147], nonzero = first => state[first] || state[first + 1];
            if ((facts & 2) && !(facts & 1) || (facts & 8) && !(facts & 4) || (facts & 32) && !(facts & 16)) return false;
            for (const [observed, refusal] of [[1, 1], [4, 2], [16, 4], [32, 8]]) {
                if ((facts & observed) && (refusals & refusal)) return false;
                if ((facts || refusals) && !(facts & observed) && !(refusals & refusal)) return false;
            }
            for (const [fact, field] of [[1, 134], [2, 136], [4, 138], [8, 140], [16, 142], [32, 144]])
                if ((facts & fact) && !nonzero(field)) return false;
            if (!nonzero(130) && (facts || refusals) || nonzero(130) && !facts && !refusals && !nonzero(132)) return false;
            return !latest || [130, 132, 134, 136, 138, 140, 142, 144].every(field => pairAtMost(pair(latest, field), pair(state, field)));
        };
        const captureSample = at => {
            const status = capture();
            if (status !== 0 && status !== 1) throw new Error('Core startup observation capture status unavailable');
            if (!status) return;
            const state = Array.from({ length: 192 }, (_, field) => readFrame(field));
            if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff) ||
                state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] ||
                state[2] < lastSequence || state[3] < lastElapsed || state[85] !== 0 ||
                state.slice(88, 96).some(Boolean) || state.slice(125, 128).some(Boolean) || state.slice(150).some(Boolean) || !startupSchema(state))
                throw new Error('Core startup observation publication is invalid');
            if (state[2] === lastSequence) {
                if (!latest || state.some((value, field) => value !== latest[field]))
                    throw new Error('Core startup observation publication changed without a new sequence');
                return;
            }
            latest = state; lastSequence = state[2]; lastElapsed = state[3]; ++samples;
            emit({ event: 'core_startup_observation_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        // A rejected copied sample must not abandon the worker's final cleanup
        // acknowledgement. Poll independently of sample validation so a
        // repeated telemetry error cannot hide actual native retirement.
        while (true) {
            try {
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('Core startup observation worker status unavailable');
                terminal = status === 1;
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core startup observation reference time');
                lastAt = at;
                // No player is expected in a frontend observation. Native
                // refusal/expiry still comes from the same worker owner.
                if (!terminal && !stopRequested && chordHeld([17, 16, 35])) {
                    if (cancel() !== 1) throw new Error('MTA Core startup observation cancellation was rejected');
                    stopRequested = true;
                    emit({ event: 'core_startup_observation_reference_stop_requested', at_ms: at });
                }
                captureSample(at);
            } catch (error) {
                trialError = trialError || String(error);
                if (!terminal) {
                    try { cancel(); stopRequested = true; } catch (_) {}
                }
            }
            if (terminal) break;
            // Cleanup may outlive its diagnostic deadline. Yielding keeps
            // CLEO responsive while the same Core/native owner retries it.
            try { wait(0); }
            catch (error) {
                trialError = trialError || String(error);
                try { cancel(); stopRequested = true; } catch (_) {}
            }
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core startup observation returned invalid unsigned final state');
        const zeroPair = first => latest !== null && latest[first] === 0 && latest[first + 1] === 0;
        const nonzeroPair = first => latest !== null && (latest[first] !== 0 || latest[first + 1] !== 0);
        const nativeClean = latest !== null && latest[43] === 1 && latest[46] === 1 && latest[23] === 1 &&
            [18, 19, 20, 21, 24, 76, 77, 78, 79, 80, 81].every(field => latest[field] === 0) && zeroPair(50);
        const refusalClean = latest !== null && ((latest[86] === 1 && latest[87] === 1 && !latest[8]) ||
            (latest[47] === 1 && latest[44] === 1));
        const cleanupPassed = latest !== null && latest[1] === 2 && latest[5] === 0 && latest[6] === 1 &&
            (nativeClean || refusalClean) && state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[13];
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        // The worker's separate Completed predicate certifies frame progress,
        // read-only ownership and retirement. Dictionary outcomes remain facts
        // for startup preflight; neither missing nor nonnull means startup-ready.
        const startupVerified = latest !== null && latest[128] >= 2 && latest[129] === 1 && nonzeroPair(130) && !latest[148] && !latest[149];
        const passed = startupVerified && !trialError && !stopRequested && cleanupPassed && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && state[16] === 0 && state[17] === 1 && state[18] === 0 &&
            latest[4] === 1 && latest[7] === 0 && latest[8] === 1 && latest[9] === 1 && latest[10] === 1 &&
            latest[11] === 1 && latest[12] === 1 && latest[13] === 1 && latest[16] > 0 && latest[17] > 0 && latest[25] === 0 &&
            nonzeroPair(54) && nonzeroPair(98) && [62, 64, 66, 68, 74].every(zeroPair);
        emit({ event: 'core_startup_observation_reference_finished', schema: 'mta_core_startup_observation_reference_v1', at_ms: lastAt,
            elapsed_ms: lastAt - startedAt, state, startup_observation_state: latest, passed, cleanup_passed: cleanupPassed,
            stop_requested: stopRequested, samples, error: trialError, full_core_ready: state[6] === 1,
            clock_writes: latest !== null && [62, 63, 64, 65, 66, 67, 68, 69, 77, 79, 80, 81].some(field => latest[field] !== 0),
            dictionary_verified: latest !== null && latest[124] === 1, lookup_mask: latest !== null ? latest[120] : 0,
            startup_verified: startupVerified, startup_facts: latest !== null ? latest[146] : 0, startup_refusals: latest !== null ? latest[147] : 0,
            input_writes: false, rendering_started: false, network_active: false, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core startup observation reference failed; inspect its saved state');
        return;
    }
    if (MTA_CORE_APPLICATION_FRAME_REFERENCE) {
        // Native frame callbacks stay inside the MTA adapter owner. Copy only
        // value records here so script scheduling cannot grant engine affinity.
        const version = bind('DE_CoreApplicationFrameApiVersion', 'X64U32');
        const begin = bind('DE_CoreApplicationFrameBegin');
        const capture = bind('DE_CoreApplicationFrameCapture');
        const readFrame = bind('DE_CoreApplicationFrameRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (version() !== 1) throw new Error('MTA Core application-frame reference API1 is required');
        enterPhase('core_application_frame_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core application-frame reference time');
        emit({ event: 'core_application_frame_reference_started', schema: 'mta_core_application_frame_reference_v1', at_ms: startedAt,
            core_api: 17, budget_ms: 10000, readiness_budget_ms: 10000, field_count: 128,
            network_active: false, input_writes: false, clock_writes: false, rendering_started: false });
        if (begin() !== 1) throw new Error('MTA Core application-frame reference worker could not start');
        let terminal = false, stopRequested = false, latest = null, samples = 0, trialError = null;
        let lastAt = startedAt, lastSequence = 0, lastElapsed = 0;
        const captureSample = at => {
            const status = capture();
            if (status !== 0 && status !== 1) throw new Error('Core application-frame capture status unavailable');
            if (!status) return;
            const state = Array.from({ length: 128 }, (_, field) => readFrame(field));
            if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff) ||
                state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] ||
                state[2] < lastSequence || state[3] < lastElapsed || state[85] !== 0 || (state.slice(88, 96).some(Boolean) || state.slice(125).some(Boolean)))
                throw new Error('Core application-frame publication is invalid');
            if (state[2] === lastSequence) {
                if (!latest || state.some((value, field) => value !== latest[field]))
                    throw new Error('Core application-frame publication changed without a new sequence');
                return;
            }
            latest = state; lastSequence = state[2]; lastElapsed = state[3]; ++samples;
            emit({ event: 'core_application_frame_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        // A rejected copied sample must not abandon the worker's final cleanup
        // acknowledgement. Poll independently of sample validation so a
        // repeated telemetry error cannot hide actual native retirement.
        while (true) {
            try {
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('Core application-frame worker status unavailable');
                terminal = status === 1;
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core application-frame reference time');
                lastAt = at;
                if (!terminal && !stopRequested && (chordHeld([17, 16, 35]) || !native('IS_PLAYER_PLAYING', 0))) {
                    if (cancel() !== 1) throw new Error('MTA Core application-frame cancellation was rejected');
                    stopRequested = true;
                    emit({ event: 'core_application_frame_reference_stop_requested', at_ms: at });
                }
                captureSample(at);
            } catch (error) {
                trialError = trialError || String(error);
                if (!terminal) {
                    try { cancel(); stopRequested = true; } catch (_) {}
                }
            }
            if (terminal) break;
            // Cleanup may outlive its diagnostic deadline. Yielding keeps
            // CLEO responsive while the same Core/native owner retries it.
            try { wait(100); }
            catch (error) {
                trialError = trialError || String(error);
                try { cancel(); stopRequested = true; } catch (_) {}
            }
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core application-frame returned invalid unsigned final state');
        const zeroPair = first => latest !== null && latest[first] === 0 && latest[first + 1] === 0;
        const nonzeroPair = first => latest !== null && (latest[first] !== 0 || latest[first + 1] !== 0);
        const nativeClean = latest !== null && latest[43] === 1 && latest[46] === 1 && latest[23] === 1 &&
            [18, 19, 20, 21, 24, 76, 77, 78, 79, 80, 81].every(field => latest[field] === 0) && zeroPair(50);
        const refusalClean = latest !== null && ((latest[86] === 1 && latest[87] === 1 && !latest[8]) ||
            (latest[47] === 1 && latest[44] === 1));
        const cleanupPassed = latest !== null && latest[1] === 2 && latest[5] === 0 && latest[6] === 1 &&
            (nativeClean || refusalClean) && state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[13];
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        // The worker's separate Completed predicate certifies frame progress,
        // read-only ownership and retirement. Dictionary outcomes remain facts
        // for startup preflight; neither missing nor nonnull means startup-ready.
        const passed = !trialError && !stopRequested && cleanupPassed && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && state[16] === 0 && state[17] === 1 && state[18] === 0 &&
            latest[4] === 1 && latest[7] === 0 && latest[8] === 1 && latest[9] === 1 && latest[10] === 1 &&
            latest[11] === 1 && latest[12] === 1 && latest[13] === 1 && latest[16] > 0 && latest[17] > 0 && latest[25] === 0 &&
            nonzeroPair(54) && nonzeroPair(98) && [62, 64, 66, 68, 74].every(zeroPair);
        emit({ event: 'core_application_frame_reference_finished', schema: 'mta_core_application_frame_reference_v1', at_ms: lastAt,
            elapsed_ms: lastAt - startedAt, state, application_frame_state: latest, passed, cleanup_passed: cleanupPassed,
            stop_requested: stopRequested, samples, error: trialError, full_core_ready: state[6] === 1,
            clock_writes: latest !== null && [62, 63, 64, 65, 66, 67, 68, 69, 77, 79, 80, 81].some(field => latest[field] !== 0),
            dictionary_verified: latest !== null && latest[124] === 1, lookup_mask: latest !== null ? latest[120] : 0,
            input_writes: false, rendering_started: false, network_active: false, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core application-frame reference failed; inspect its saved state');
        return;
    }
    if (MTA_CORE_CLOCK_REFERENCE) {
        // The first live clock reference asks only for SDK reads. The worker
        // owns all callbacks and retirement; this script copies scalar evidence.
        const version = bind('DE_CoreClockApiVersion', 'X64U32');
        const begin = bind('DE_CoreClockBegin');
        const capture = bind('DE_CoreClockCapture');
        const readClock = bind('DE_CoreClockRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (version() !== 1) throw new Error('MTA Core clock reference API1 is required');
        enterPhase('core_clock_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core clock reference time');
        emit({ event: 'core_clock_reference_started', schema: 'mta_core_clock_reference_v1', at_ms: startedAt,
            core_api: 17, budget_ms: 10000, readiness_budget_ms: 10000, field_count: 96,
            network_active: false, input_writes: false, clock_writes: false, rendering_started: false });
        if (begin() !== 1) throw new Error('MTA Core clock reference worker could not start');
        let terminal = false, stopRequested = false, latest = null, samples = 0, trialError = null;
        let lastAt = startedAt, lastSequence = 0, lastElapsed = 0;
        const captureSample = at => {
            const status = capture();
            if (status !== 0 && status !== 1) throw new Error('Core clock capture status unavailable');
            if (!status) return;
            const state = Array.from({ length: 96 }, (_, field) => readClock(field));
            if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff) ||
                state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] ||
                state[2] < lastSequence || state[3] < lastElapsed || state[85] !== 0 || state.slice(88).some(Boolean))
                throw new Error('Core clock publication is invalid');
            if (state[2] === lastSequence) {
                if (!latest || state.some((value, field) => value !== latest[field]))
                    throw new Error('Core clock publication changed without a new sequence');
                return;
            }
            latest = state; lastSequence = state[2]; lastElapsed = state[3]; ++samples;
            emit({ event: 'core_clock_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        // A rejected copied sample must not abandon the worker's final cleanup
        // acknowledgement. Poll independently of clock/sample validation so a
        // repeated telemetry error cannot hide actual native retirement.
        while (true) {
            try {
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('Core clock worker status unavailable');
                terminal = status === 1;
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core clock reference time');
                lastAt = at;
                if (!terminal && !stopRequested && (chordHeld([17, 16, 35]) || !native('IS_PLAYER_PLAYING', 0))) {
                    if (cancel() !== 1) throw new Error('MTA Core clock cancellation was rejected');
                    stopRequested = true;
                    emit({ event: 'core_clock_reference_stop_requested', at_ms: at });
                }
                captureSample(at);
            } catch (error) {
                trialError = trialError || String(error);
                if (!terminal) {
                    try { cancel(); stopRequested = true; } catch (_) {}
                }
            }
            if (terminal) break;
            // Cleanup may outlive its diagnostic deadline. Yielding keeps
            // CLEO responsive while the same Core/native owner retries it.
            try { wait(100); }
            catch (error) {
                trialError = trialError || String(error);
                try { cancel(); stopRequested = true; } catch (_) {}
            }
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core clock returned invalid unsigned final state');
        const zeroPair = first => latest !== null && latest[first] === 0 && latest[first + 1] === 0;
        const nonzeroPair = first => latest !== null && (latest[first] !== 0 || latest[first + 1] !== 0);
        const nativeClean = latest !== null && latest[43] === 1 && latest[46] === 1 && latest[23] === 1 &&
            [18, 19, 20, 21, 24, 76, 77, 78, 79, 80, 81].every(field => latest[field] === 0) && zeroPair(50);
        const refusalClean = latest !== null && ((latest[86] === 1 && latest[87] === 1 && !latest[8]) ||
            (latest[47] === 1 && latest[44] === 1));
        const cleanupPassed = latest !== null && latest[1] === 2 && latest[5] === 0 && latest[6] === 1 &&
            (nativeClean || refusalClean) && state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[13];
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const passed = !trialError && !stopRequested && cleanupPassed && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && state[16] === 0 && state[17] === 1 && state[18] === 0 &&
            state[6] === 0 && latest[4] === 1 && latest[7] === 0 && latest[8] === 1 && latest[9] === 1 &&
            latest[10] === 1 && latest[11] === 1 && latest[12] === 1 && latest[13] === 1 && latest[16] > 0 &&
            latest[17] > 0 && latest[25] === 0 && latest[26] === 0 && latest[34] > 0 && latest[33] === latest[34] &&
            [35, 37, 38, 39, 40, 41, 47, 86, 87].every(field => latest[field] === 0) && latest[83] > 0 &&
            latest[84] >= 10000 && nonzeroPair(54) && nonzeroPair(60) && [62, 64, 66, 68, 74].every(zeroPair);
        emit({ event: 'core_clock_reference_finished', schema: 'mta_core_clock_reference_v1', at_ms: lastAt,
            elapsed_ms: lastAt - startedAt, state, clock_state: latest, passed, cleanup_passed: cleanupPassed,
            stop_requested: stopRequested, samples, error: trialError, full_core_ready: state[6] === 1,
            clock_writes: latest !== null && [62, 63, 64, 65, 66, 67, 68, 69, 77, 79, 80, 81].some(field => latest[field] !== 0),
            input_writes: false, rendering_started: false, network_active: false, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core clock reference failed; inspect its saved state');
        return;
    }
    if (MTA_CORE_GUI_FRONTEND_INPUT_REFERENCE || MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || MTA_CORE_PERSISTENT_FRONTEND) {
        const persistentMode = MTA_CORE_PERSISTENT_FRONTEND;
        const startupMode = MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE || persistentMode;
        const clockStartupMode = MTA_CORE_GUI_FRONTEND_STARTUP_REFERENCE;
        const trialApi = clockStartupMode ? 2 : 1;
        const fieldCount = persistentMode ? 288 : 256;
        const schema = persistentMode ? 'mta_core_persistent_frontend_v1' : 'mta_core_gui_frontend_startup_v2';
        const coreApi = persistentMode ? 16 : startupMode ? 19 : 14;
        const eventPrefix = persistentMode ? 'core_persistent_frontend' : startupMode ? 'core_gui_frontend_startup_reference' : 'core_gui_frontend_input_reference';
        const version = bind(persistentMode ? 'DE_CorePersistentFrontendApiVersion' : startupMode ? 'DE_CoreGuiFrontendStartupApiVersionV2' : 'DE_CoreGuiFrontendInputApiVersion', 'X64U32');
        const begin = bind(persistentMode ? 'DE_CorePersistentFrontendBegin' : startupMode ? 'DE_CoreGuiFrontendStartupBeginV2' : 'DE_CoreGuiFrontendInputBegin', persistentMode ? 'X64U32' : 'X64I32');
        const captureLifecycle = startupMode ? bind(persistentMode ? 'DE_CorePersistentFrontendCaptureLifecycle' : 'DE_CoreGuiFrontendStartupCapture') : null;
        const readLifecycle = startupMode ? bind(persistentMode ? 'DE_CorePersistentFrontendReadLifecycle' : 'DE_CoreGuiFrontendStartupRead', 'X64U32') : null;
        const captureClock = clockStartupMode ? bind('DE_CoreGuiFrontendStartupCaptureClockV2') : null;
        const readClock = clockStartupMode ? bind('DE_CoreGuiFrontendStartupReadClockV2', 'X64U32') : null;
        const captureClockOwner = clockStartupMode ? bind('DE_CoreGuiFrontendStartupCaptureClockOwnerV2') : null;
        const readClockOwner = clockStartupMode ? bind('DE_CoreGuiFrontendStartupReadClockOwnerV2', 'X64U32') : null;
        const capture = bind(persistentMode ? 'DE_CorePersistentFrontendCapture' : 'DE_CoreGuiFrontendInputCapture');
        const readInput = bind(persistentMode ? 'DE_CorePersistentFrontendRead' : 'DE_CoreGuiFrontendInputRead', 'X64U32');
        const heartbeat = persistentMode ? bind('DE_CorePersistentFrontendHeartbeat') : null;
        const poll = bind('DE_CoreStartupPoll'), cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (version() !== trialApi) throw new Error(clockStartupMode ? 'Core frontend startup API2 is required'
            : startupMode ? 'Core frontend startup API1 is required' : 'Core frontend input API1 is required');
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            ...(persistentMode ? { core_persistent_frontend: true, provenance: 'mta_renewable_completed_core_frontend', core_api: coreApi, trial_api: 1 }
                : startupMode ? { core_gui_frontend_startup_reference: true, provenance: 'mta_completed_core_clock_then_frontend', core_api: coreApi, trial_api: trialApi }
                : { core_gui_frontend_input_reference: true, provenance: 'mta_core_owned_frontend_native_input', core_api: coreApi, frontend_input_trial_api: 1 }),
            adapter_abi: 6, network_active: false, core_scoped_native_input_planned: true, native_pad_writes: false,
            native_player_control_lease_planned: false, native_player_control_writes: false,
            gameplay_ready: false, full_mta_ready: false, camera_capture_verified: false });
        enterPhase(eventPrefix);
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core frontend input clock');
        emit({ event: eventPrefix + '_started', at_ms: startedAt, core_api: coreApi,
            ...(startupMode ? { schema, started_at_ms: startedAt, trial_api: trialApi, lifecycle_fields: 96, input_fields: fieldCount,
                ...(clockStartupMode ? { clock_fields: 96, clock_owner_fields: 32, clock_workload_ms: 2000, clock_readiness_budget_ms: 10000,
                    clock_writes: false, same_completed_core_owner_required: true } : {}) }
                : { frontend_input_trial_api: 1 }),
            fields: fieldCount, sample_interval_ms: 100, poll_interval_ms: 50, maximum_duration_ms: persistentMode ? 0 : clockStartupMode ? 50000 : 35000,
            display_duration_ms: persistentMode ? 0 : 20000, ...(persistentMode ? { host_heartbeat_budget_ms: 1000, native_heartbeat_budget_ms: 500 } : {}), native_acquire_ms: 5000, native_player_control_writes: false });
        const generation = begin();
        if (!Number.isInteger(generation) || generation < 1 || generation > 0xffffffff || (!persistentMode && generation !== 1))
            throw new Error('MTA Core frontend input worker could not start');
        if (persistentMode) emit({ event: eventPrefix + '_generation', at_ms: startedAt, generation });
        let terminal = false, cancelRequested = false, cancelAccepted = false, trialError = null;
        let lastAt = startedAt, nextSampleAt = startedAt, latest = null, samples = 0;
        let lifecycle = null, terminalInputCaptured = false, hostLeaseLost = false;
        let clockState = null, clockOwnerState = null, clockSamples = 0, clockStageEmitted = false;
        let terminalClockCaptured = false, terminalClockOwnerCaptured = false;
        const unsigned = state => state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff);
        const pairPresent = (state, field) => state[field] !== 0 || state[field + 1] !== 0;
        const pairEqual = (state, first, second) => state[first] === state[second] && state[first + 1] === state[second + 1];
        const range = (first, end) => Array.from({ length: end - first }, (_, field) => first + field);
        const clockRetired = state => {
            if (state === null || state[1] !== 2 || state[5] !== 0 || state[6] !== 1) return false;
            if (!state[8]) {
                const permitted = [0, 1, 2, 3, 4, 6, 38, 86];
                return [2, 3, 11, 14, 16].includes(state[4]) && state[38] === (state[4] === 11 ? 1 : 0) &&
                    state.every((value, field) => permitted.includes(field) || value === 0);
            }
            if (state[47]) return state[44] === 1 &&
                [18, 19, 20, 21, 24, 50, 51, 76, 77, 78, 79, 80, 81].every(field => state[field] === 0);
            return state[43] === 1 && state[46] === 1 && state[23] === 1 &&
                [18, 19, 20, 21, 24, 50, 51, 76, 77, 78, 79, 80, 81].every(field => state[field] === 0);
        };
        const clockWorkload = state => clockRetired(state) && state[4] === 1 &&
            [8, 9, 10, 11, 12, 13, 46].every(field => state[field] === 1) && state[16] > 0 && state[17] > 0 &&
            pairPresent(state, 14) && pairPresent(state, 54) && pairPresent(state, 60) &&
            state[33] === state[34] && state[34] > 0 && state[83] > 0 && state[84] >= 2000 && state[84] <= 2250 &&
            [7, 25, 26, 35, 37, 38, 39, 40, 41, 47, 62, 63, 64, 65, 66, 67, 68, 69, 74, 75, 85, 86, 87].every(field => !state[field]);
        const clockOwnerValid = state => unsigned(state) && state[0] === 1 && state[1] === 2 && state[2] > 0 &&
            [3, 4, 5, 6, 23].every(field => state[field] === 1) && state[7] > 0 &&
            [8, 9, 10, 11, 12, 13, 14, 15, 18, 19, 20, 21, 22, ...range(24, 32)].every(field => state[field] === 0);
        const clockOwnerPreflightRefused = state => unsigned(state) && state[0] === 1 && state[1] === 2 && state[2] > 0 &&
            [3, 4, 5, 23].every(field => state[field] === 1) && state[7] > 0 && state[21] === 4 &&
            [6, 8, 9, 10, 11, 12, 13, 14, 15, 18, 19, 20, 22, ...range(24, 32)].every(field => state[field] === 0);
        const captureClockStage = at => {
            const captured = captureClock();
            if (captured !== 0 && captured !== 1) throw new Error('Completed Core clock capture status unavailable');
            if (captured) {
                const value = Array.from({ length: 96 }, (_, field) => readClock(field));
                const booleans = [5, 6, 7, 8, 9, 10, 11, 12, 13, 18, 19, 20, 21, 22, 23, 24, 43, 44, 46, 47, 77, 79, 80, 81, 85, 86, 87];
                if (!unsigned(value) || value[0] !== 1 || ![1, 2, 3].includes(value[1]) || !value[2] ||
                    booleans.some(field => value[field] > 1) || value[4] > 16 || value[25] > 14 || value[26] > 14 ||
                    value[85] || value.slice(88).some(Boolean) || value.slice(62, 70).some(Boolean) ||
                    (value[5] && value[6]) || (value[1] === 1 && (value[4] || value[5] || value[6])) ||
                    (value[1] === 3 && (!value[5] || value[6])))
                    throw new Error('Invalid completed Core clock scalar state');
                if (clockState && (value[2] < clockState[2] || value[3] < clockState[3] ||
                    (pairPresent(clockState, 14) && (value[14] !== clockState[14] || value[15] !== clockState[15])) ||
                    (clockState[16] && value[16] !== clockState[16]) || (clockState[17] && value[17] !== clockState[17])))
                    throw new Error('Completed Core clock changed generation, owner or publication order');
                if (clockState && value[2] === clockState[2]) {
                    if (value.some((field, index) => field !== clockState[index]))
                        throw new Error('Completed Core clock changed without a new sequence');
                } else {
                    if (clockState && clockState[1] === 2) throw new Error('Completed Core clock published after retirement');
                    clockState = value; ++clockSamples;
                    emit({ event: eventPrefix + '_clock_sample', at_ms: at, elapsed_ms: at - startedAt, clock_state: value });
                }
                if (terminal) terminalClockCaptured = true;
            }
            const ownerCaptured = captureClockOwner();
            if (ownerCaptured !== 0 && ownerCaptured !== 1) throw new Error('Completed Core clock owner capture status unavailable');
            if (!ownerCaptured) return;
            const owner = Array.from({ length: 32 }, (_, field) => readClockOwner(field));
            const preflightRefusal = clockState === null && clockOwnerPreflightRefused(owner);
            if (!preflightRefusal && (!clockOwnerValid(owner) || !clockWorkload(clockState) || clockState[17] !== owner[2]))
                throw new Error('Completed Core clock owner is not the retired read-only producer');
            if (clockOwnerState && owner.some((value, field) => value !== clockOwnerState[field]))
                throw new Error('Completed Core clock owner cache changed after its boundary');
            clockOwnerState = owner;
            if (terminal) terminalClockOwnerCaptured = true;
            if (preflightRefusal) return;
            if (!clockStageEmitted) {
                clockStageEmitted = true;
                emit({ event: eventPrefix + '_clock_stage', schema, trial_api: trialApi, core_api: coreApi, at_ms: at,
                    elapsed_ms: at - startedAt, clock_state: clockState, clock_owner_state: clockOwnerState,
                    clock_read_only_workload_verified: true, clock_writes: false, provider_core_retained: true,
                    input_writes: false, rendering_started: false, network_active: false, remote_peds_created: false, full_mta_ready: false });
            }
        };
        const frontendClean = state => state.slice(96, 128).every(value => !value) ||
            (state[96] === 1 && state[97] === 4 && state[113] === 1 && [102, 112, 115, 116, 117].every(field => !state[field]));
        const consoleClean = state => state.slice(128, 160).every(value => !value) ||
            (state[128] === 1 && [0, 4].includes(state[129]) && state[149] === 1 &&
                [132, 133, 136, 137, 138, 150, 151, 156].every(field => !state[field]));
        const bindingsClean = state => state.slice(176, 208).every(value => !value) ||
            (state[176] === 1 && [0, 4].includes(state[177]) && state[190] === 1 && [186, 191, 197].every(field => !state[field]));
        const nativeClean = state => state[238] === 1 && [208, 209, 210, 211, 222, 223, 239, 243].every(field => !state[field]) &&
            pairEqual(state, 214, 220);
        const ownersClean = state => state[1] === 2 && state[6] === 1 && [5, 41, 43, 49, 50, 51, 59, 72, 75, 76, 77, 162, 169, 170].every(field => !state[field]) &&
            [9, 39, 78, 79, 80].every(field => state[field] === 1) && (!state[161] || state[171] === 1) &&
            frontendClean(state) && consoleClean(state) && bindingsClean(state) && nativeClean(state);
        const requestCancel = reason => {
            cancelRequested = true;
            if (!cancelAccepted) {
                if (cancel() !== 1) throw new Error('MTA Core frontend input cancellation was rejected');
                cancelAccepted = true;
                emit({ event: eventPrefix + '_stop_requested', at_ms: lastAt, reason });
            }
        };
        const captureSample = at => {
            const captured = capture();
            if (captured !== 0 && captured !== 1) throw new Error('Core frontend input capture status unavailable');
            if (!captured) return;
            if (clockStartupMode && !clockStageEmitted)
                throw new Error('Core frontend input appeared before its completed clock owner boundary');
            const state = Array.from({ length: fieldCount }, (_, field) => readInput(field));
            const booleans = [5, 6, 7, 8, 9, 10, 11, 19, 20, 21, 30, 31, 32, 37, 39, 43, 44, 45, 49, 50, 51, 52, 53, 54,
                55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 72, 73, 74, 75, 76, 77, 78, 79, 80, 86,
                100, 101, 102, 103, 104, 106, 107, 108, 109, 110, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124,
                131, 132, 133, 134, 135, 136, 137, 148, 149, 150, 151, 152, 153, 154, 155, 156,
                161, 162, 171, 172, 173, 179, 180, 186, 188, 189, 190, 191, 192, 194, 195, 196, 197,
                208, 210, 232, 236, 237, 238, 239, 241, 243, 244, 245];
            const reserved = [...range(88, 96), ...range(125, 128), 159, 174, 175, ...range(198, 208), 209, 211, 229, 231,
                233, 234, 235, ...range(246, 256)];
            if (!unsigned(state) || state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] || state[4] > 11 ||
                booleans.some(field => state[field] > 1) || reserved.some(field => state[field]) || state[228] > 18 ||
                ![0, 2].includes(state[18]) || state[23] > 6 || state[41] > 4 || state[42] > 10 || state[47] > 9 || state[48] > 9 ||
                [44, 45, 53, 54, 110, 119, 120, 122, 123, 148, 153, 154, 155, 194, 195, 196, 244, 245].some(field => state[field]) ||
                ![0, 1].includes(state[96]) || ![0, 1].includes(state[128]) || state[160] !== 1 || ![0, 1].includes(state[176]) ||
                (state[96] && (![1, 2, 3, 4, 5].includes(state[97]) || !state[98] || !state[118])) ||
                (state[128] && (state[129] > 5 || !state[152] || state[157] !== 255 || state[138] > 2 || state[141] > 3)) ||
                (state[176] && (state[177] > 5 || !state[192])))
                throw new Error('Invalid Core frontend input scalar state');
            if (persistentMode && (state[85] !== 0 || state[256] !== 1 || state[257] !== generation || state[258] !== 0 ||
                [259, 262, 263].some(field => state[field] > 1) || state[265] !== 1000 || state[266] !== 500 ||
                state[264] > 6 || state[269] > 5 || state.slice(270, 288).some(Boolean) || (state[262] && (state[263] || (!state[259] && !(state[1] === 3 && state[5] === 1 && state[269] !== 0)))) ||
                (state[1] === 2 && (state[262] || !state[269] || (pairPresent(state, 260) && (!state[263] || !state[264]))))))
                throw new Error('Invalid persistent Core frontend lifetime state');
            if ((state[5] && state[6]) || (state[6] && !ownersClean(state)) ||
                (state[238] && !nativeClean(state)) || (state[237] && (!state[236] || !state[232] ||
                    ![212, 214, 216].every(field => pairPresent(state, field)))) ||
                // Enabled is historical opt-in even while deferred/hidden.
                // Actual focused/event input needs completed native admission.
                (!state[171] && (state[162] || pairPresent(state, 165)) && (!state[237] || !state[210] || state[238])) ||
                (state[171] && (state[162] || state[169] || state[170])) ||
                (state[179] && state[177] === 2 && (!state[180] || !state[186] || !state[188] || !state[189] || !state[191])) ||
                (state[113] && [112, 114, 115, 116, 117].some(field => state[field])))
                throw new Error('Invalid Core frontend input ownership state');
            if (latest && (state[2] < latest[2] || state[3] < latest[3])) throw new Error('Core frontend input publication order is invalid');
            if (latest && state[2] === latest[2]) {
                if (state.some((value, field) => value !== latest[field])) throw new Error('Core frontend input changed without a new sequence');
                if (startupMode && terminal) terminalInputCaptured = true;
                return;
            }
            if (startupMode && terminal) terminalInputCaptured = true;
            latest = state; ++samples;
            emit({ event: eventPrefix + '_sample', at_ms: at, elapsed_ms: at - startedAt,
                ...(startupMode ? { input_values: state } : { state }) });
        };
        // Polling transports evidence only. The worker retains and ends its
        // native scopes even if CLEO pauses or this copied sample is rejected.
        while (true) {
            try {
                // The clock may retain native peers. Its V2 owner must still
                // receive retirement polls after script timing/input errors.
                const earlyStatus = clockStartupMode ? poll() : null;
                if (clockStartupMode) {
                    if (earlyStatus !== 0 && earlyStatus !== 1) throw new Error('Core frontend input worker status unavailable');
                    terminal = earlyStatus === 1;
                }
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core frontend input clock');
                lastAt = at;
                const status = clockStartupMode ? earlyStatus : poll();
                if (status !== 0 && status !== 1) throw new Error('Core frontend input worker status unavailable');
                terminal = status === 1;
                if (!terminal && chordHeld([17, 16, 35])) requestCancel(stopKey);
                if (!terminal && persistentMode && !hostLeaseLost && heartbeat(generation) !== 1) {
                    hostLeaseLost = true;
                    emit({ event: eventPrefix + '_host_heartbeat_rejected', at_ms: at, generation });
                }
                if (!terminal && !persistentMode && at - startedAt >= (clockStartupMode ? 60000 : 45000)) requestCancel('worker_deadline');
                if (at >= nextSampleAt || terminal) {
                    if (clockStartupMode) captureClockStage(at);
                    captureSample(at); nextSampleAt = at + 100;
                }
                if (terminal) break;
            } catch (error) {
                trialError = trialError || String(error);
                try { requestCancel('error'); } catch (_) {}
                if (terminal) break;
            }
            try { wait(50); }
            catch (error) { trialError = trialError || String(error); try { requestCancel('wait_error'); } catch (_) {} }
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        const terminalAt = startupMode ? Date.now() : null;
        if (startupMode && (!Number.isSafeInteger(terminalAt) || terminalAt < lastAt))
            trialError = trialError || 'Invalid Core frontend startup terminal clock';
        // Read this separate report only after the worker actually completes.
        // A copied GUI sample cannot prove that its completed Core/backend owner
        // survived view retirement and then reached explicit shutdown.
        if (startupMode) {
            try {
                if (captureLifecycle() !== 1) throw new Error('Core frontend startup terminal capture unavailable');
                const values = Array.from({ length: 96 }, (_, field) => readLifecycle(field));
                if (!unsigned(values)) throw new Error('Invalid Core frontend startup unsigned lifecycle state');
                for (let first = 0; first < 96; first += 32) {
                    const value = values.slice(first, first + 32);
                    if (value.every(field => field === 0)) continue;
                    if (value[0] !== 1 || ![1, 2, 3, 4, 5].includes(value[1]) || !value[2] || value[9] > 5 || value[21] > 6 ||
                        [3, 4, 5, 6, 8, 10, 11, 12, 13, 14, 15, 18, 19, 20, 23].some(field => value[field] > 1) ||
                        [18, 19, 20, ...range(24, 32)].some(field => value[field]) || (value[13] && value[14]) ||
                        (value[5] && (!value[3] || !value[4])) || (value[6] && !value[5]) || (value[8] && !value[3]) ||
                        (!value[8] && [9, 10, 11, 12].some(field => value[field])) ||
                        (value[1] === 4 && (value[14] !== 1 || [5, 6, 8, 9, 10, 11, 12, 13, 15, 16, 17].some(field => value[field]))))
                        throw new Error('Invalid Core frontend startup lifecycle state');
                }
                const populated = [0, 32, 64].filter(first => values[first] === 1);
                const owners = populated.map(first => values[first + 2]);
                if (owners.some(owner => owner !== owners[0])) throw new Error('Core frontend startup changed lifecycle owner thread');
                if (populated.some((first, index) => index > 0 &&
                    (values[first + 7] < values[populated[index - 1] + 7] || values[first + 22] < values[populated[index - 1] + 22])))
                    throw new Error('Core frontend startup lifecycle counters moved backwards');
                lifecycle = values;
            } catch (error) { trialError = trialError || String(error); }
        }
        const lifecycleStopped = lifecycle !== null && lifecycle[64] === 1 && lifecycle[65] === 4 && lifecycle[67] === 1 && lifecycle[78] === 1 && lifecycle[87] === 1 &&
            [69, 70, 72, 73, 74, 75, 76, 77, 79, 80, 81].every(field => !lifecycle[field]);
        const noViewAttempted = lifecycleStopped && [0, 32, 64].every(first =>
            lifecycle.slice(first, first + 32).every(value => !value) ||
            (lifecycle[first + 22] === 0 && lifecycle[first + 23] === 1 && [8, 9, 10, 11, 12].every(field => !lifecycle[first + field])));
        const lifecycleInputMatches = lifecycle !== null && latest !== null &&
            [81, 98, 130, 178].every(field => !latest[field] || latest[field] === lifecycle[2]);
        const startupWorkerRetired = unsigned(state) && state.slice(0, 8).every(value => !value) && lifecycle !== null &&
            state[8] === lifecycle[1] && state[9] <= 5 && state[10] === 0 && state[11] <= 3 && state[12] <= 3 &&
            !(state[12] & ~state[11]) && state[13] === 1 && state[14] === 0 && state[16] <= (clockStartupMode ? 27 : 25) && state[17] <= 1 && !state[18] &&
            (!clockStartupMode || !state[16] || state[17] === 0);
        const noClockPreflight = clockStartupMode && clockState === null && noViewAttempted &&
            lifecycle[1] === 2 && lifecycle[33] === 2 && [35, 36, 37, 55].every(field => lifecycle[field] === 1) &&
            lifecycle[38] === 0 && lifecycle[53] === 4 && lifecycle[54] === 0 && state[16] === 27 && state[17] === 0 &&
            terminalClockOwnerCaptured && clockOwnerState !== null && clockOwnerPreflightRefused(clockOwnerState) &&
            clockOwnerState.every((value, field) => value === lifecycle[32 + field]);
        const noClockFailedBegin = clockStartupMode && clockState === null && noViewAttempted &&
            lifecycle[1] === 5 && lifecycle[5] === 0 && lifecycle.slice(32, 64).every(value => !value) && state[16] === 21 && state[17] === 0;
        const clockCleanup = !clockStartupMode || (terminalClockCaptured && clockRetired(clockState)) || noClockPreflight || noClockFailedBegin;
        const workerRetired = (state[16] === 0 && state[17] === 1) || (state[16] === 12 && state[17] === 0 && cancelAccepted);
        const expectedBackendPinned = clockStartupMode
            ? Number((clockState !== null && clockState[13] === 1) || (latest !== null && latest[57] === 1))
            : latest === null ? 0 : latest[57];
        const cleanupPassed = startupMode
            ? terminal && startupWorkerRetired && lifecycleStopped && clockCleanup &&
                ((terminalInputCaptured && latest !== null && lifecycleInputMatches && ownersClean(latest) && state[15] === expectedBackendPinned) ||
                    (latest === null && noViewAttempted && state[15] === expectedBackendPinned))
            : terminal && unsigned(state) && latest !== null && ownersClean(latest) &&
                state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[57] &&
                !(state[12] & ~state[11]) && workerRetired && !state[18];
        const fenceComplete = latest && !(latest[35] === 0xffffffff && latest[36] === 0xffffffff) &&
            (latest[36] > latest[34] || (latest[36] === latest[34] && latest[35] >= latest[33]));
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const lifecyclePassed = lifecycleStopped && [0, 32, 64].every(first => lifecycle[first] === 1 && lifecycle[first + 2] === lifecycle[2]) &&
            lifecycle[1] === 2 && [3, 4, 5, 23].every(field => lifecycle[field] === 1) && lifecycle[7] > 0 &&
            [6, 8, 9, 10, 11, 12, 13, 14, 15, 21, 22].every(field => !lifecycle[field]) &&
            lifecycle[33] === 2 && [35, 36, 37, 38, 54, 55].every(field => lifecycle[field] === 1) &&
            lifecycle[39] > lifecycle[7] && [40, 41, 42, 43, 44, 45, 46, 47, 53, 85].every(field => !lifecycle[field]) &&
            lifecycle[68] === 1 && lifecycle[86] === 1 && lifecycle[87] === 1 && state[9] === 0 && state[16] === 0 && state[17] === 1;
        const clockLifecyclePassed = !clockStartupMode || (terminalClockCaptured && terminalClockOwnerCaptured && clockStageEmitted &&
            clockWorkload(clockState) && clockOwnerValid(clockOwnerState) && lifecycle !== null &&
            clockState[17] === clockOwnerState[2] && clockOwnerState[2] === lifecycle[2] &&
            clockOwnerState[7] >= lifecycle[7] && lifecycle[39] > clockOwnerState[7] &&
            (lifecycle[16] & ~clockOwnerState[16]) === 0 && (lifecycle[17] & ~clockOwnerState[17]) === 0 &&
            clockOwnerState[16] === lifecycle[48] && clockOwnerState[17] === lifecycle[49]);
        const workerPassed = startupMode ? lifecyclePassed : expected.every((value, field) => state[field] === value);
        const passed = !trialError && !cancelRequested && cleanupPassed && workerPassed && clockLifecyclePassed && latest !== null &&
            latest[4] === 1 && [8, 9, 10, 11, 19, 20, 21, 30, 31, 32, 37, 55, 56, 58, 60, 61, 62, 63, 64, 65, 66, 86,
                96, 106, 107, 108, 109, 113, 118, 124, 128, 131, 149, 152, 160, 161, 171, 176, 179, 180, 188, 189, 190, 192,
                232, 236, 237, 238].every(field => latest[field] === 1) &&
            [7, 22, 23, 42, 48, 52, 73, 172, 222, 223, 226, 227, 228, 229, 241].every(field => !latest[field]) &&
            [12, 14, 16, 33, 212, 214, 216].every(field => pairPresent(latest, field)) && fenceComplete && latest[38] > 10000 &&
            latest[24] > 0 && latest[27] === 87 && latest[28] > 0 && latest[28] <= 16384 && latest[29] > 0 && latest[29] <= 16384 &&
            latest[46] > 0 && latest[47] === 9 && latest[68] >= 2 && latest[67] === latest[68] + latest[87] && !latest[69] &&
            latest[70] >= latest[68] && latest[81] > 0 && latest[82] > 0 && latest[83] === 1 && latest[84] > 0 && latest[85] === (persistentMode ? 0 : 20000) &&
            latest[99] >= 2 && latest[181] > 0 && latest[182] > 0 && latest[184] > 0 && latest[187] >= 2 &&
            (persistentMode ? latest[269] === 1 && latest[259] === 1 && (latest[103] === 1 || latest[173] === 1) && latest[263] === 1 && latest[264] === 5 && pairPresent(latest, 260) && pairPresent(latest, 267) && latest[242] > 35000 : (latest[242] >= 20000 || latest[103] === 1 || latest[173] === 1));
        const consoleCommands = latest !== null && latest[131] === 1 && latest[139] > 0 && latest[142] > 0 &&
            [1, 2].includes(latest[141]) && (latest[141] !== 1 || latest[146] > 0);
        emit({ event: eventPrefix + '_finished', at_ms: startupMode ? terminalAt : Date.now(), elapsed_ms: lastAt - startedAt, state,
            ...(startupMode ? { schema, core_api: coreApi, trial_api: trialApi, started_at_ms: startedAt,
                lifecycle_values: lifecycle, input_values: latest, cancel_requested: cancelRequested,
                ...(clockStartupMode ? { clock_state: clockState, clock_owner_state: clockOwnerState, clock_samples: clockSamples,
                    completed_core_clock_verified: clockLifecyclePassed, clock_stage_emitted: clockStageEmitted,
                    same_completed_core_owner_verified: lifecyclePassed && clockLifecyclePassed, clock_writes: false } : {}),
                ...(persistentMode ? { generation, host_lease_lost: latest !== null && latest[269] === 3, host_heartbeat_rejected: hostLeaseLost } : {}),
                completed_core_lifecycle_verified: lifecyclePassed && cleanupPassed } : {}),
            passed, cleanup_passed: cleanupPassed, stop_requested: cancelRequested, error: trialError, samples,
            own_surface_workload_verified: passed, native_scope_workload_verified: passed, composition_present_verified: passed,
            actual_console_commands_verified: consoleCommands, actual_about_clicks: latest ? latest[105] : 0,
            actual_quit_requested: latest ? latest[103] === 1 : false,
            native_scoped_write_steps: latest ? latest.slice(214, 216) : [0, 0],
            native_scoped_restored_steps: latest ? latest.slice(220, 222) : [0, 0],
            native_pad_writes: latest ? pairPresent(latest, 214) : false, native_player_control_writes: false,
            native_queue_commands_issued: false, native_backbuffer_touched: false, remote_peds_created: false,
            network_active: false, full_core_ready: false, gameplay_ready: false, full_mta_ready: false, camera_capture_verified: false });
        if (!passed) throw new Error(startupMode ? 'MTA completed Core frontend startup incomplete; inspect its saved state'
            : 'MTA Core frontend input incomplete; inspect its saved state');
        return;
    }
    if (MTA_CORE_GUI_FRONTEND_REFERENCE) {
        const version = bind('DE_CoreGuiFrontendApiVersion', 'X64U32');
        const begin = bind('DE_CoreGuiFrontendBegin');
        const capture = bind('DE_CoreGuiFrontendCapture');
        const readGui = bind('DE_CoreGuiFrontendRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll'), cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        const controlBridge = { capture: bind('DE_CoreGuiFrontendControlCapture'),
            read: bind('DE_CoreGuiFrontendControlRead', 'X64U32'),
            ack: bind('DE_CoreGuiFrontendControlAck'), heartbeat: bind('DE_CoreGuiFrontendControlHeartbeat'),
            revoke: bind('DE_CoreGuiFrontendControlRevoke'), restored: bind('DE_CoreGuiFrontendControlRestored') };
        const focused = bind('DE_CoreGuiFrontendControlFocused');
        if (version() !== 1) throw new Error('Core GUI frontend API1 is required');
        const lease = new PlayerControlLease({
            stopRequested: () => chordHeld([17, 16, 35]),
            isFocused: () => focused() === 1,
            isReady: () => native('IS_PLAYER_PLAYING', 0), localPed: () => native('GET_PLAYER_CHAR', 0),
            doesPedExist: ped => native('DOES_CHAR_EXIST', ped), isOnFoot: ped => native('IS_CHAR_ON_FOOT', ped),
            isControlOn: () => native('IS_PLAYER_CONTROL_ON', 0),
            setControl: enabled => native('SET_PLAYER_CONTROL', 0, enabled)
        }, controlBridge, { log: emit });
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            core_gui_frontend_reference: true, provenance: 'mta_core_owned_gui_frontend', core_api: 13, frontend_trial_api: 1,
            adapter_abi: 6, network_active: false, input_write_trial: true, input_writes: false,
            native_player_control_lease_planned: true, native_player_control_writes: false, native_pad_writes: false,
            remote_peds_created: false, native_queue_commands_issued: false, native_backbuffer_touched: false,
            gameplay_ready: false, full_mta_ready: false, camera_capture_verified: false });
        enterPhase('core_gui_frontend_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core GUI frontend clock');
        emit({ event: 'core_gui_frontend_reference_started', at_ms: startedAt, core_api: 13, frontend_trial_api: 1,
            sample_interval_ms: 100, control_poll_interval_ms: 50, device_wait_budget_ms: 10000,
            control_acquire_ms: 5000, display_duration_ms: 30000, script_control_deadline_ms: 35000,
            heartbeat_expiry_ms: 1000, cleanup_deadline_ms: 2000 });
        if (begin() !== 1) throw new Error('MTA Core GUI frontend worker could not start');
        let terminal = false, cancelRequested = false, cancelAccepted = false, trialError = null;
        let lastAt = startedAt, nextSampleAt = startedAt, latest = null, samples = 0;
        const unsigned = state => state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff);
        const requestCancel = reason => {
            cancelRequested = true; lease.stop(reason);
            if (!cancelAccepted) {
                if (cancel() !== 1) throw new Error('MTA Core GUI frontend cancellation was rejected');
                cancelAccepted = true;
                emit({ event: 'core_gui_frontend_reference_stop_requested', at_ms: lastAt, reason });
            }
        };
        const captureSample = at => {
            const captured = capture();
            if (captured !== 0 && captured !== 1) throw new Error('Core GUI frontend capture status unavailable');
            if (!captured) return;
            const state = Array.from({ length: 160 }, (_, field) => readGui(field));
            const booleanFields = [5, 6, 7, 8, 9, 10, 11, 19, 20, 21, 30, 31, 32, 37, 39, 43, 44, 45,
                49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 72, 73, 74,
                75, 76, 77, 78, 79, 80, 86, 100, 101, 102, 103, 104, 106, 107, 108, 109, 110,
                112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124,
                129, 130, 139, 140, 141, 143, 144, 145, 146, 147, 148, 149, 152, 154, 155, 156, 157];
            if (!unsigned(state) || state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] || state[4] > 11 ||
                booleanFields.some(field => state[field] > 1) || ![0, 2].includes(state[18]) || state[23] > 6 ||
                state[41] > 4 || state[42] > 10 || state[47] > 9 || state[48] > 9 ||
                state.slice(88, 96).some(Boolean) || state.slice(125, 128).some(Boolean) || state.slice(158).some(Boolean) ||
                [44, 45, 53, 54, 110, 119, 120, 122, 123, 156, 157].some(field => state[field]) ||
                ![0, 1].includes(state[96]) || state[128] !== 1)
                throw new Error('Invalid Core GUI frontend scalar state');
            const frontend = state.slice(96, 128);
            const frontendClean = frontend.every(value => !value) ||
                (frontend[1] === 4 && frontend[17] === 1 &&
                    [6, 16, 19, 20, 21].every(field => frontend[field] === 0) && state[155] === 1);
            if ((state[5] && state[6]) || (state[9] && state[43]) ||
                (state[6] && (state[1] !== 2 || state[5] || !state[9] || !state[39] || state[43] ||
                    state.slice(49, 52).some(Boolean) || state[59] || state[41] || state.slice(75, 78).some(Boolean) || state[72] ||
                    ![78, 79, 80].every(field => state[field] === 1) || !frontendClean || state[137] || state[138] ||
                    (state[129] && !state[139]) ||
                    (state[143] && (!state[146] || !state[147] || !state[148] || state[145])))))
                throw new Error('Core GUI frontend claimed cleanup with retained ownership');
            const pairPresent = field => state[field] !== 0 || state[field + 1] !== 0;
            if ((state[1] === 2 && (!state[6] || !state[4])) || (state[1] === 3 && (!state[5] || state[6])) ||
                (!state[10] && (state.slice(12, 19).some(Boolean) || state[58])) ||
                (state[58] && (!state[10] || state[18] !== 2 || ![12, 14, 16].every(pairPresent))) ||
                (state[19] && (![8, 9, 10, 11, 58].every(field => state[field] === 1) || state[42])) ||
                // StartGpu requests controls before creating a GUI session; a
                // refused handoff may complete a failed workload with19=0.
                (state[21] && (!state[19] || !state[20] || !state[154])) ||
                (state[37] && (![19, 30, 31, 32, 55].every(field => state[field] === 1) || state[38] <= 10000)) ||
                (state[4] === 1 && (!state[20] || !state[21])) ||
                (state[35] === 0xffffffff && state[36] === 0xffffffff && !state[52]))
                throw new Error('Invalid Core GUI frontend rendering ownership state');
            if ((!state[143] && state.slice(142, 150).some(Boolean)) || (state[143] && !state[142]) ||
                (state[145] && (!state[144] || state[146] || state[148] || state[149])) ||
                (state[147] && (!state[143] || !state[146] || state[145])))
                throw new Error('Invalid Core GUI frontend control ownership state');
            // Enabled records the historical interaction opt-in. Detachment
            // retires live input without erasing that admission evidence.
            if ((state[129] && !state[139] && (![9, 143, 144, 145].every(field => state[field] === 1) || state[146])) ||
                (state[148] && (!state[146] || !state[147])) || (state[144] && !state[143]) ||
                (state[154] && (!state[96] || !state[9] || !state[144] || !state[129] || !state[19])) ||
                (state[139] && (state[130] || state[137] || state[138])) ||
                (state[113] && (state[112] || state[114] || state[115] || state[116] || state[117])))
                throw new Error('Invalid Core GUI frontend input ownership state');
            if ((frontend[1] === 0 && (frontend.some(Boolean) || state[154])) ||
                (frontend[1] !== 0 && (frontend[0] !== 1 || ![1, 2, 3, 4, 5].includes(frontend[1]) || !frontend[2] || !frontend[22])) ||
                (frontend[1] === 2 && ![10, 11, 12, 13, 21, 28].every(field => frontend[field] === 1)) ||
                (frontend[1] === 4 && (!frontend[17] || [6, 16, 19, 20, 21].some(field => frontend[field]))) ||
                (state[155] && frontend[1] !== 0 && (frontend[1] !== 4 || !frontend[17])))
                throw new Error('Invalid Core GUI frontend lifecycle state');
            if (latest && (state[2] < latest[2] || state[3] < latest[3]))
                throw new Error('Core GUI frontend publication order is invalid');
            if (latest && state[2] === latest[2]) {
                if (state.some((value, field) => value !== latest[field])) throw new Error('Core GUI frontend changed without a new sequence');
                return;
            }
            latest = state; ++samples;
            emit({ event: 'core_gui_frontend_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        // A failure closes admission, but this loop keeps every live owner:
        // input detaches, the script restores its exact native state, then Core
        // drains its independently owned GPU/GUI resources before final release.
        while (true) {
            let at = lastAt;
            try {
                at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core GUI frontend clock');
                lastAt = at;
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('Core GUI frontend worker status unavailable');
                terminal = status === 1;
                lease.advance(at);
                if (lease.error && !trialError) trialError = lease.error;
                if (lease.stopReason && lease.stopReason !== 'worker_revoked') requestCancel(lease.stopReason);
                if (!terminal && at - startedAt >= 50000) requestCancel('worker_deadline');
                if (at >= nextSampleAt || terminal) { captureSample(at); nextSampleAt = at + 100; }
                if (terminal && (lease.completed || lease.finishWithoutRequest())) break;
            } catch (error) {
                trialError = trialError || String(error);
                lease.stop('error');
                try { requestCancel('error'); } catch (_) {}
                // Control cleanup is independent of snapshot validation/poll
                // failures; keep retrying it even if presentation is broken.
                lease.advance(Number.isSafeInteger(at) && at >= lastAt ? at : lastAt);
                if (terminal && (lease.completed || lease.finishWithoutRequest())) break;
            }
            try { wait(50); }
            catch (error) {
                trialError = trialError || String(error); lease.stop('wait_error');
                try { requestCancel('wait_error'); } catch (_) {}
                // A recoverable host wait failure cannot skip native restore.
                // Forced runtime/process termination remains outside script's
                // cleanup contract, so no success is claimed for that case.
            }
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        const control = lease.snapshot();
        // Worker error12 records accepted cancellation after its owned cleanup;
        // it is not an unload failure. Keep the workload failed, while requiring
        // the same independent GUI/native retirement proof as a normal finish.
        const workerRetired = (state[16] === 0 && state[17] === 1) ||
            (state[16] === 12 && state[17] === 0 && cancelAccepted);
        const cleanupPassed = terminal && unsigned(state) && latest !== null && latest[1] === 2 && latest[6] === 1 && !latest[5] &&
            !latest[59] && control.completed &&
            (!control.mutation_attempted || control.native_restored_verified) &&
            state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[57] &&
            !(state[12] & ~state[11]) && workerRetired && state[18] === 0;
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const pairPresent = field => latest !== null && (latest[field] !== 0 || latest[field + 1] !== 0);
        const fenceComplete = latest !== null && !(latest[35] === 0xffffffff && latest[36] === 0xffffffff) &&
            (latest[36] > latest[34] || (latest[36] === latest[34] && latest[35] >= latest[33]));
        const passed = !trialError && !cancelRequested && cleanupPassed && expected.every((value, field) => state[field] === value) &&
            latest[4] === 1 && [8, 9, 10, 11, 19, 20, 21, 30, 31, 32, 37, 55, 56, 58, 60, 61, 62, 63, 64, 65, 66, 86,
                96, 106, 107, 108, 109, 113, 118, 124, 128, 129, 139, 143, 144, 146, 147, 148, 154, 155].every(field => latest[field] === 1) &&
            !latest[7] && !latest[22] && !latest[23] && !latest[42] && !latest[48] && !latest[52] && !latest[73] &&
            !latest[140] && !latest[149] && !latest[152] &&
            latest[18] === 2 && [12, 14, 16, 33].every(pairPresent) && fenceComplete && latest[38] > 10000 &&
            latest[24] > 0 && latest[27] === 87 && latest[28] > 0 && latest[28] <= 16384 && latest[29] > 0 && latest[29] <= 16384 &&
            latest[46] > 0 && latest[47] === 9 && latest[68] >= 2 && latest[67] === latest[68] + latest[87] && !latest[69] &&
            latest[70] >= latest[68] && latest[81] > 0 && latest[82] > 0 && latest[83] === 1 && latest[84] > 0 &&
            latest[85] === 30000 && latest[99] >= 2 && (latest[153] >= 30000 || latest[103] === 1 || latest[141] === 1) &&
            latest[151] === 1000 && control.acquired && control.native_initial === true &&
            control.native_disabled_verified && control.native_restored_verified && control.restored_acknowledged;
        emit({ event: 'core_gui_frontend_reference_finished', at_ms: Date.now(), elapsed_ms: lastAt - startedAt,
            state, control, passed, cleanup_passed: cleanupPassed, stop_requested: cancelRequested, error: trialError, samples,
            own_surface_workload_verified: passed, composition_present_verified: passed,
            actual_about_clicks: latest ? latest[105] : 0, actual_quit_requested: latest ? latest[103] === 1 : false,
            actual_credits_visible: latest ? latest[104] === 1 : false,
            full_core_ready: false, full_mta_ready: false, gameplay_ready: false, camera_capture_verified: false,
            network_active: false, input_writes: control.mutation_attempted,
            native_player_control_writes: control.mutation_attempted,
            native_player_control_write_attempts: control.disable_attempts + control.restore_attempts,
            native_pad_writes: false, remote_peds_created: false,
            native_queue_commands_issued: false, native_backbuffer_touched: false });
        if (!passed) throw new Error('MTA Core GUI frontend incomplete; inspect its saved state');
        return;
    }
    if (MTA_CORE_GUI_SURFACE_REFERENCE) {
        // A correlated device/window lease is consumed only after native End.
        // Core draws through MTA's own child/DComp swapchain and direct queue;
        // this path never receives native queue or backbuffer write permission.
        const version = bind('DE_CoreGuiSurfaceApiVersion', 'X64U32');
        const begin = bind('DE_CoreGuiSurfaceBegin');
        const capture = bind('DE_CoreGuiSurfaceCapture');
        const readGui = bind('DE_CoreGuiSurfaceRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (version() !== 1) throw new Error('Core GUI surface API1 is required');
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            core_gui_surface_reference: true, provenance: 'mta_core_owned_gui_surface', core_api: 12, surface_api: 1, adapter_abi: 6,
            network_active: false, input_writes: false, remote_peds_created: false,
            native_queue_commands_issued: false, native_backbuffer_touched: false });
        enterPhase('core_gui_surface_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core GUI surface clock');
        emit({ event: 'core_gui_surface_reference_started', at_ms: startedAt, core_api: 12, surface_api: 1,
            sample_interval_ms: 100, device_wait_budget_ms: 10000, display_duration_ms: 8000, cleanup_deadline_ms: 2000 });
        if (begin() !== 1) throw new Error('MTA Core GUI surface worker could not start');
        let terminal = false, stopRequested = false, lastAt = startedAt, latest = null, samples = 0;
        const unsigned = values => values.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff);
        const captureSample = at => {
            const captured = capture();
            if (captured !== 0 && captured !== 1) throw new Error('Core GUI surface capture status unavailable');
            if (!captured) return;
            const state = Array.from({ length: 96 }, (_, field) => readGui(field));
            const booleanFields = [5, 6, 7, 8, 9, 10, 11, 19, 20, 21, 30, 31, 32, 37, 39, 43, 44, 45,
                49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 72, 73, 74,
                75, 76, 77, 78, 79, 80, 86];
            if (!unsigned(state) || state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] || state[4] > 11 ||
                booleanFields.some(field => state[field] > 1) || ![0, 2].includes(state[18]) || state[23] > 6 ||
                state[41] > 4 || state[42] > 10 || state[47] > 9 || state[48] > 9 || state.slice(88).some(Boolean) || state[44] || state[45])
                throw new Error('Invalid Core GUI surface scalar state');
            if ((state[5] && state[6]) || (state[9] && state[43]) ||
                (state[6] && (state[1] !== 2 || state[5] || !state[9] || !state[39] || state[43] ||
                    state.slice(49, 52).some(Boolean) || state[59] || state[41] || state.slice(75, 78).some(Boolean) || state[72] || ![78, 79, 80].every(field => state[field] === 1))))
                throw new Error('Core GUI surface claimed cleanup with retained ownership');
            const pairPresent = field => state[field] !== 0 || state[field + 1] !== 0;
            // A surface can verify its first frame while the display interval is
            // still running. Readback needs owned rendering, not final success.
            if ((state[1] === 2 && (!state[6] || !state[4])) || (state[1] === 3 && (!state[5] || state[6])) ||
                (!state[10] && (state.slice(12, 19).some(Boolean) || state[58])) ||
                (state[58] && (!state[10] || state[18] !== 2 || ![12, 14, 16].every(pairPresent))) ||
                (state[19] && (![8, 9, 10, 11, 58].every(field => state[field] === 1) || state[42])) ||
                (state[20] && !state[19]) || (state[21] && (!state[19] || !state[20])) ||
                (state[37] && ![19, 30, 31, 32].every(field => state[field] === 1)) || (state[4] === 1 && (!state[20] || !state[21])) ||
                (state[35] === 0xffffffff && state[36] === 0xffffffff && !state[52]))
                throw new Error('Invalid Core GUI surface ownership state');
            if (latest && (state[2] < latest[2] || state[3] < latest[3]))
                throw new Error('Core GUI surface publication order is invalid');
            if (latest && state[2] === latest[2]) {
                if (state.some((value, field) => value !== latest[field]))
                    throw new Error('Core GUI surface changed without a new sequence');
                return;
            }
            latest = state;
            ++samples;
            emit({ event: 'core_gui_surface_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        try {
            while (true) {
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core GUI surface clock');
                lastAt = at;
                if (!stopRequested && (chordHeld([17, 16, 35]) || !native('IS_PLAYER_PLAYING', 0))) {
                    if (cancel() !== 1) throw new Error('MTA Core GUI surface cancellation was rejected');
                    stopRequested = true;
                    emit({ event: 'core_gui_surface_reference_stop_requested', at_ms: at });
                }
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('Core GUI surface worker status unavailable');
                captureSample(at);
                if (status === 1) { terminal = true; break; }
                wait(100);
            }
        } catch (error) {
            if (!terminal) { try { cancel(); } catch (_) {} }
            throw error;
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!unsigned(state)) throw new Error('Invalid Core GUI surface final worker state');
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const cleanupPassed = latest !== null && latest[1] === 2 && latest[6] === 1 && latest[5] === 0 && latest[7] === 0 &&
            latest[9] === 1 && latest[39] === 1 && latest[41] === 0 && latest[43] === 0 && latest.slice(49, 52).every(value => value === 0) &&
            latest[59] === 0 && latest.slice(75, 78).every(value => value === 0) && latest[72] === 0 && [78, 79, 80].every(field => latest[field] === 1) &&
            state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[57];
        const pairPresent = field => latest !== null && (latest[field] !== 0 || latest[field + 1] !== 0);
        const fenceComplete = latest !== null && !(latest[35] === 0xffffffff && latest[36] === 0xffffffff) &&
            (latest[36] > latest[34] || (latest[36] === latest[34] && latest[35] >= latest[33]));
        const passed = !stopRequested && cleanupPassed && expected.every((value, field) => state[field] === value) &&
            state[16] === 0 && state[17] === 1 && state[18] === 0 && state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 &&
            latest[4] === 1 && [8, 10, 11, 19, 20, 21, 30, 31, 32, 37, 53, 54, 55, 56, 58,
                60, 61, 62, 63, 64, 65, 66, 78, 79, 80, 86].every(field => latest[field] === 1) &&
            latest[18] === 2 && [12, 14, 16, 33].every(pairPresent) && latest[22] === 0 && latest[23] === 0 &&
            latest[24] > 0 && latest[27] === 87 && latest[28] > 0 && latest[28] <= 16384 && latest[29] > 0 && latest[29] <= 16384 &&
            fenceComplete && latest[38] > 0 && latest[42] === 0 && latest[44] === 0 && latest[45] === 0 && latest[46] > 0 &&
            latest[47] === 9 && latest[48] === 0 && latest[52] === 0 && latest[68] >= 2 && latest[67] === latest[68] + latest[87] &&
            latest[69] === 0 && latest[70] >= latest[68] && latest[73] === 0 && latest[81] > 0 && latest[82] > 0 &&
            latest[83] === 1 && latest[84] > 0 && latest[85] === 8000 && latest[3] >= 8000;
        emit({ event: 'core_gui_surface_reference_finished', at_ms: Date.now(), elapsed_ms: Date.now() - startedAt, state,
            passed, cleanup_passed: cleanupPassed, stop_requested: stopRequested, samples, own_surface_workload_verified: passed, composition_present_verified: passed,
            full_core_ready: false, visible_gta_drawing_verified: false, network_active: false, input_writes: false,
            remote_peds_created: false, native_queue_commands_issued: false, native_backbuffer_touched: false });
        if (!passed) throw new Error('MTA Core GUI surface incomplete; inspect its saved state');
        return;
    }
    if (MTA_CORE_GUI_STARTUP_REFERENCE) {
        // Core preloads cgui, takes the explicit strong device lease and fully
        // ends native observation before using MTA's own queue/offscreen target.
        // Only scalar evidence crosses this bridge; script receives no COM pointer.
        const version = bind('DE_CoreGuiStartupApiVersion', 'X64U32');
        const begin = bind('DE_CoreGuiStartupBegin');
        const capture = bind('DE_CoreGuiStartupCapture');
        const readGui = bind('DE_CoreGuiStartupRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (version() !== 1) throw new Error('Core GUI startup API1 is required');
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            core_gui_startup_reference: true, provenance: 'mta_core_owned_d3d12_gui', core_api: 11, gui_api: 1, adapter_abi: 6,
            network_active: false, input_writes: false, remote_peds_created: false,
            native_queue_commands_issued: false, native_backbuffer_touched: false });
        enterPhase('core_gui_startup_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core GUI startup clock');
        emit({ event: 'core_gui_startup_reference_started', at_ms: startedAt, core_api: 11, gui_api: 1,
            sample_interval_ms: 100, device_wait_budget_ms: 10000, gpu_budget_ms: 10000, cleanup_deadline_ms: 2000 });
        if (begin() !== 1) throw new Error('MTA Core GUI startup worker could not start');
        let terminal = false, stopRequested = false, lastAt = startedAt, latest = null, samples = 0;
        const unsigned = values => values.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff);
        const captureSample = at => {
            const captured = capture();
            if (captured !== 0 && captured !== 1) throw new Error('Core GUI startup capture status unavailable');
            if (!captured) return;
            const state = Array.from({ length: 64 }, (_, field) => readGui(field));
            const booleanFields = [5, 6, 7, 8, 9, 10, 11, 19, 20, 21, 30, 31, 32, 37, 39, 43, 44, 45, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59];
            if (!unsigned(state) || state[0] !== 1 || ![1, 2, 3].includes(state[1]) || !state[2] || state[4] > 11 ||
                booleanFields.some(field => state[field] > 1) || ![0, 2].includes(state[18]) || state[46] > 2 ||
                state[47] > 8 || state[48] > 8 || state[60] || state[61] || state[62] || state[63] || state[44] || state[45])
                throw new Error('Invalid Core GUI startup scalar state');
            if (state[6] && (state[5] || !state[9] || !state[39] || state[43] || state[49] || state[50] || state[51] || state[59]))
                throw new Error('Core GUI startup claimed cleanup with retained ownership');
            if (latest && (state[2] < latest[2] || state[3] < latest[3]))
                throw new Error('Core GUI startup publication order is invalid');
            if (latest && state[2] === latest[2]) {
                if (state.some((value, field) => value !== latest[field]))
                    throw new Error('Core GUI startup changed without a new sequence');
                return;
            }
            latest = state;
            ++samples;
            emit({ event: 'core_gui_startup_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        try {
            while (true) {
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core GUI startup clock');
                lastAt = at;
                if (!stopRequested && (chordHeld([17, 16, 35]) || !native('IS_PLAYER_PLAYING', 0))) {
                    if (cancel() !== 1) throw new Error('MTA Core GUI startup cancellation was rejected');
                    stopRequested = true;
                    emit({ event: 'core_gui_startup_reference_stop_requested', at_ms: at });
                }
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('Core GUI startup worker status unavailable');
                captureSample(at);
                if (status === 1) { terminal = true; break; }
                wait(100);
            }
        } catch (error) {
            if (!terminal) { try { cancel(); } catch (_) {} }
            throw error;
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!unsigned(state)) throw new Error('Invalid Core GUI startup final worker state');
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const cleanupPassed = latest !== null && latest[1] === 2 && latest[6] === 1 && latest[5] === 0 && latest[7] === 0 &&
            latest[9] === 1 && latest[39] === 1 && latest[43] === 0 && latest.slice(49, 52).every(value => value === 0) && latest[59] === 0 &&
            state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === latest[57];
        const pairPresent = field => latest !== null && (latest[field] !== 0 || latest[field + 1] !== 0);
        const fenceComplete = latest !== null && (latest[36] > latest[34] || (latest[36] === latest[34] && latest[35] >= latest[33]));
        const passed = !stopRequested && cleanupPassed && expected.every((value, field) => state[field] === value) &&
            state[16] === 0 && state[17] === 1 && state[18] === 0 && state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 &&
            latest[4] === 1 && latest[8] === 1 && latest[10] === 1 && latest[11] === 1 && latest[18] === 2 && latest[58] === 1 &&
            [12, 14, 16, 33].every(pairPresent) && latest[19] === 1 && latest[20] === 1 && latest[21] === 1 && latest[22] === 0 && latest[23] === 0 &&
            latest[24] === 1 && latest[27] === 87 && latest[28] === 640 && latest[29] === 480 && latest[30] === 1 && latest[31] === 1 && latest[32] === 1 &&
            fenceComplete && latest[37] === 1 && latest[38] > 10000 && latest[42] === 0 && latest[44] === 0 && latest[45] === 0 && latest[46] === 2 &&
            latest[52] === 0 && latest.slice(53, 57).every(value => value === 1);
        emit({ event: 'core_gui_startup_reference_finished', at_ms: Date.now(), elapsed_ms: Date.now() - startedAt, state,
            passed, cleanup_passed: cleanupPassed, stop_requested: stopRequested, samples, own_gpu_workload_verified: passed,
            full_core_ready: false, visible_gta_drawing_verified: false, network_active: false, input_writes: false,
            remote_peds_created: false, native_queue_commands_issued: false, native_backbuffer_touched: false });
        if (!passed) throw new Error('MTA Core GUI startup incomplete; inspect its saved state');
        return;
    }
    if (MTA_CORE_RENDER_REFERENCE) {
        // Core owns the optional backend observer and all teardown on its
        // worker. Script reads coherent scalar snapshots; it draws nothing
        // and never receives viewport, swapchain or device pointers.
        const observationApi = MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE ? 6 : MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE ? 5 : MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE ? 4 : MTA_CORE_RENDER_GPU_REFERENCE ? 3 : 2;
        const coreApi = MTA_CORE_RENDER_NATIVE_DISPATCH_REFERENCE ? 10 : MTA_CORE_RENDER_FRAME_BOUNDARY_REFERENCE ? 9 : MTA_CORE_RENDER_CUSTOM_PRESENT_REFERENCE ? 8 : MTA_CORE_RENDER_GPU_REFERENCE ? 7 : 6;
        const renderApiVersion = bind('DE_CoreRenderApiVersionV' + observationApi, 'X64U32');
        const begin = bind('DE_CoreRenderBeginV' + observationApi);
        const capture = bind('DE_CoreRenderCaptureV' + observationApi);
        const readRender = bind('DE_CoreRenderReadV' + observationApi, 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        if (renderApiVersion() !== observationApi) throw new Error('Core renderer observation API ' + observationApi + ' is required');
        const requestedRoute = MTA_CORE_RENDER_ROUTE === 'd3d11' ? 1 : 2;
        const expectedPresence = requestedRoute === 1 ? 15 : 3;
        const expectedKnown = requestedRoute === 1 ? 15 : 19;
        // These are metadata eligibility checks, not permission to submit GPU
        // work. Engine queue ordering, target states and resize remain separate.
        const gpuEligible = state => state[54] === 0 && state[57] <= 1 && state[58] === 1 && state[61] === 7 && state[63] >= 2 && state[63] <= 16 && state[62] < state[63] && state[64] > 0 &&
            state[66] > 0 && state[66] <= 32768 && state[67] > 0 && state[67] <= 32768 &&
            state[68] === state[66] && state[69] === 0 && state[70] === state[67] && state[71] === state[64] &&
            state[72] === 1 && state[73] === 0 && state[74] === 0 && state[76] === 1 && state[77] === 1;
        const gpuSupported = state => state[50] === 19 && state[52] === 1 && state[53] === 1 && state[51] === 0 && state[75] === 1 && gpuEligible(state);
        const compare64 = (state, a, b) => state[a + 1] === state[b + 1] ? Math.sign(state[a] - state[b]) : Math.sign(state[a + 1] - state[b + 1]);
        const gpuConsistent = (state, previous) => {
            const sum = state[46] + state[48];
            if (state[44] !== sum % 0x100000000 || state[45] !== state[47] + state[49] + Math.floor(sum / 0x100000000) ||
                compare64(state, 44, 19) !== 0 || state[50] > 19 || state[52] > 1 || state[53] > 1 || state[61] > 7 || state[74] > 1 ||
                state[75] > 6 || state[78] !== 0 || state[79] !== 0)
                return false;
            if (previous && [44, 46, 48].some(field => state[field + 1] < previous[field + 1] ||
                    (state[field + 1] === previous[field + 1] && state[field] < previous[field])))
                return false;
            if (state[44] === 0 && state[45] === 0)
                return state.slice(46, 80).every(value => value === 0);
            if (state[50] === 0 || state[75] === 0 || (state[53] && !gpuSupported(state)))
                return false;
            if (state[75] === 1)
                return gpuSupported(state) && (state[46] !== 0 || state[47] !== 0);
            if (state[53] !== 0 || (state[48] === 0 && state[49] === 0))
                return false;
            if (state[75] === 2)
                return state[51] === 0 && (state[52] === 1 ? state[50] === 19 && !gpuEligible(state) :
                    state[50] === 2 ? state[74] === 1 : state[50] === 3 && state[74] === 0 && (state[76] !== 1 || state[77] !== 1));
            if (state[52] !== 0) return false;
            if (state[75] === 3)
                return (state[50] === 1 || state[50] === 3 || (state[50] >= 4 && state[50] <= 16)) && state[51] >= 0x80000000;
            if (state[75] === 4) return state[50] >= 4 && state[50] <= 16 && state[51] === 0x8000ffff;
            if (state[75] === 5) return state[50] === 17 && state[51] === 0;
            return state[75] === 6 && state[50] === 18 && state[51] === 0x8000ffff;
        };
        const customPresentConsistent = state => {
            const [status, implementation, signatures, policies] = state.slice(80, 84);
            if (status > 7 || signatures > 127) return false;
            if (state[44] === 0 && state[45] === 0)
                return status === 0 && implementation === 0 && signatures === 0 && policies === 0;
            if (status === 0) return false;
            if (status === 2)
                return state[74] === 1 && implementation === 1 && signatures === 127 && policies === 15;
            if (implementation !== 0 || policies !== 0 || ([1, 3, 7].includes(status) && signatures !== 0)) return false;
            return status === 1 ? state[74] === 0 : [5, 7].includes(status) || state[74] === 1;
        };
        const boundaryConsistent = (state, previous, offset = 84, expectedProfile = 1) => {
            // Validate each independent tail against its own profile/counters;
            // neither can supply missing evidence for the other hook.
            if (offset !== 84) {
                state = state.slice(0, 84).concat(state.slice(offset, offset + 26));
                if (previous) previous = previous.slice(0, 84).concat(previous.slice(offset, offset + 26));
            }
            const [status, profile, facts, presentHresult] = state.slice(84, 88);
            const [stage, queryHresult] = state.slice(108, 110);
            const pairs = [92, 94, 96, 98, 100, 102];
            const anyPair = field => state[field] !== 0 || state[field + 1] !== 0;
            if (status > 10 || (profile !== 0 && profile !== expectedProfile) || facts > 255 || state[90] > 0x7fffffff || state[91] > 1 ||
                (!state[91] && state[90]) || state[107] > 3 || stage > 9 || compare64(state, 94, 92) > 0)
                return false;
            if (previous && pairs.some(field => state[field + 1] < previous[field + 1] ||
                    (state[field + 1] === previous[field + 1] && state[field] < previous[field])))
                return false;
            if (!state[44] && !state[45]) return state.slice(84, 110).every(value => value === 0);
            // Fatal earlier COM cleanup can disarm before this separate query
            // begins. A zero tail then describes no Present association at all.
            if (!status) return state[30] === 10 && state[13] === 0 && state.slice(84, 110).every(value => value === 0);
            if (status === 1 || status === 10)
                return profile === (status === 10 ? expectedProfile : 0) && !facts && !presentHresult && !stage && !queryHresult &&
                    state.slice(88, 92).every(value => value === 0) && !state[104];
            if (status === 5) {
                const entered = profile === expectedProfile && anyPair(92) && anyPair(94) && state[104] !== 0;
                return stage >= 1 && stage <= 9 && queryHresult >= 0x80000000 &&
                    (stage !== 9 || queryHresult === 0x8000ffff) &&
                    (entered || (stage === 1 && facts === 0 && state[104] === 0 && presentHresult === 0));
            }
            // An owned-patch mismatch can refuse before any Present entry.
            if (status === 8 && !state[104])
                return profile === expectedProfile && !facts && !presentHresult && !stage && !queryHresult && state.slice(88, 92).every(value => value === 0);
            if (profile !== expectedProfile || !anyPair(92) || !state[104]) return false;
            if (status === 2 || status === 9)
                return facts === 255 && state[80] === 2 && state[88] === state[89] && state[89] < 16 &&
                    state[90] === 0 && state[91] === 1 && state[104] === state[25] && !state[107] && stage === 9 && queryHresult === 0 &&
                    (status === 2 ? presentHresult < 0x80000000 && compare64(state, 92, 94) > 0 : presentHresult >= 0x80000000 && anyPair(94));
            if (!anyPair(94)) return false;
            if (status === 4 || status === 8)
                return !facts && !stage && !queryHresult && state.slice(88, 92).every(value => value === 0);
            if (status === 3) return stage >= 1 && stage <= 8 && queryHresult === 1;
            if (status === 6) return stage === 8 && queryHresult === 1 && facts === 127;
            return status === 7 && ((stage === 0 && queryHresult === 0 && facts === 0) ||
                (stage === 8 && queryHresult === 1 && facts === 127) || (stage === 9 && queryHresult === 0 && facts === 127));
        };
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            core_render_reference: true, provenance: 'mta_core_native_render_observation', core_api: coreApi,
            observation_api: observationApi, requested_route: requestedRoute,
            network_active: false, input_writes: false, remote_peds_created: false });
        enterPhase('core_render_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core render clock');
        emit({ event: 'core_render_reference_started', at_ms: startedAt, core_api: coreApi, observation_api: observationApi,
            requested_route: requestedRoute, sample_interval_ms: 100, budget_ms: 10000 });
        if (begin(requestedRoute) !== 1) throw new Error('MTA Core renderer observation worker could not start');
        let terminal = false, stopRequested = false, lastAt = startedAt, lastSequence = 0, lastElapsed = -1;
        let latest = null, samples = 0;
        const captureSample = at => {
            const captured = capture();
            if (captured !== 0 && captured !== 1) throw new Error('Core render capture status unavailable');
            if (!captured) return;
            const state = Array.from({ length: observationApi === 6 ? 136 : observationApi === 5 ? 110 : observationApi === 4 ? 84 : observationApi === 3 ? 80 : 44 }, (_, field) => readRender(field));
            if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
                throw new Error('Core render returned invalid unsigned state');
            if (state[0] !== observationApi || ![1, 2, 3].includes(state[1]) || state[2] < lastSequence || state[3] < lastElapsed)
                throw new Error('Core render publication order is invalid');
            // Requested route is an admission choice, while observed route
            // requires a returned native callback. Never infer it from DLLs.
            if (state[40] !== requestedRoute || ![0, requestedRoute].includes(state[41]) ||
                state[42] !== (state[41] ? expectedKnown : 0) || state[43] !== (state[41] && requestedRoute === 2 ? 1 : 0) ||
                state[37] !== (state[41] ? expectedPresence : 0) || state[38] !== 0 || state[39] !== 0 ||
                (state[41] !== 0 && ((state[19] === 0 && state[20] === 0) || state[31] !== 1)) ||
                (state[41] === 0 && (state[19] !== 0 || state[20] !== 0 || state.slice(25, 30).some(value => value !== 0) || state[31] !== 0)))
                throw new Error('Core render route or presence evidence is contradictory');
            if (state[3] > at - startedAt + 250) throw new Error('Core render elapsed time exceeds its script clock');
            // Add split64 counters with exact integer arithmetic, without
            // relying on lossy Number conversion or a new FFI numeric type.
            const outcomes = [19, 21, 33, 35];
            const lowSum = outcomes.reduce((sum, field) => sum + state[field], 0);
            const highSum = outcomes.reduce((sum, field) => sum + state[field + 1], Math.floor(lowSum / 0x100000000));
            const low = lowSum % 0x100000000;
            if (highSum > state[18] || (highSum === state[18] && low > state[17]) ||
                state[24] > state[18] || (state[24] === state[18] && state[23] > state[17]))
                throw new Error('Core render outcomes exceed native callback entries');
            if (observationApi >= 3 && !gpuConsistent(state, latest))
                throw new Error('Core GPU ownership metadata or counters are contradictory');
            // Classification preserves API3's unsupported custom-present result.
            // The additive tail describes checked code/association, never a GPU frame boundary.
            if (observationApi >= 4 && !customPresentConsistent(state))
                throw new Error('Core custom-present classification is contradictory');
            if (observationApi >= 5 && !boundaryConsistent(state, latest))
                throw new Error('Core scoped Present association or lifecycle counters are contradictory');
            if (observationApi === 6 && !boundaryConsistent(state, latest, 110, 2))
                throw new Error('Core native dispatch association or lifecycle counters are contradictory');
            if (state[2] === lastSequence) {
                if (!latest || state.some((value, field) => value !== latest[field]))
                    throw new Error('Core render publication changed without a new sequence');
                return;
            }
            lastSequence = state[2]; lastElapsed = state[3]; latest = state;
            ++samples;
            emit({ event: 'core_render_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
        };
        try {
            while (true) {
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core render clock');
                lastAt = at;
                if (!stopRequested) {
                    const stop = chordHeld([17, 16, 35]);
                    if (stop || !native('IS_PLAYER_PLAYING', 0)) {
                        if (cancel() !== 1) throw new Error('MTA Core render cancellation was rejected');
                        stopRequested = true;
                        emit({ event: 'core_render_reference_stop_requested', at_ms: at, reason: stop ? stopKey : 'loading' });
                    }
                }
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('MTA Core render worker status unavailable');
                captureSample(at);
                if (status === 1) { terminal = true; break; }
                // Pending hook detachment retains Core and keeps yielding,
                // including after any diagnostic cleanup deadline has elapsed.
                wait(100);
            }
        } catch (error) {
            if (!terminal) { try { cancel(); } catch (_) {} }
            throw error;
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core render returned invalid unsigned final state');
        const now = Date.now();
        if (!Number.isSafeInteger(now) || now < lastAt) throw new Error('Invalid Core render clock');
        const pinned = latest ? latest[9] : 0;
        const cleanupPassed = state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === pinned &&
            latest !== null && latest[1] === 2 && latest[6] === 1 && latest[10] === 0 && latest[13] === 0 && latest[32] === 0;
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const runResult = state[17] === 1 && state[16] === 0 ? 1 : 0;
        const observed = latest !== null && latest[1] === 2 && latest[3] >= 10000 && latest[3] <= 12000 && latest[4] === 1 &&
            latest[5] > 0 && latest[7] > 0 && (latest[15] !== 0 || latest[16] !== 0) &&
            latest[8] === 0 && latest[9] === 1 && latest[11] === 1 && latest[12] === 1 && latest[14] === 1 &&
            (latest[17] !== 0 || latest[18] !== 0) && (latest[19] !== 0 || latest[20] !== 0) &&
            latest.slice(21, 25).every(value => value === 0) && latest[25] !== 0 &&
            latest[26] > 0 && latest[26] <= 32768 && latest[27] > 0 && latest[27] <= 32768 &&
            latest[29] <= 1 && latest[30] === 0 && latest[31] === 1 && latest[32] === 0 &&
            latest[33] === 0 && latest[34] === 0 && latest[37] === expectedPresence &&
            latest[38] === 0 && latest[39] === 0 && latest[40] === requestedRoute &&
            latest[41] === requestedRoute && latest[42] === expectedKnown && latest[43] === (requestedRoute === 2 ? 1 : 0);
        const gpuObserved = observationApi < 3 || (latest !== null && gpuSupported(latest) &&
            (latest[46] !== 0 || latest[47] !== 0) && latest[48] === 0 && latest[49] === 0);
        const passed = observationApi < 5 && !stopRequested && runResult === 1 && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && cleanupPassed && state[18] === 0 && observed && gpuObserved;
        emit({ event: 'core_render_reference_finished', at_ms: now, elapsed_ms: now - startedAt, state, run_result: runResult,
            passed, cleanup_passed: cleanupPassed, stop_requested: stopRequested, samples,
            full_core_ready: observationApi >= 5 ? false : state[6] === 1, rendering_started: false, network_active: false,
            input_writes: false, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core renderer observation incomplete; inspect its saved state');
        return;
    }
    if (MTA_CORE_MOVEMENT_REFERENCE) {
        // Core owns XML, configured bindings and the eligible local write scope.
        // JS only observes coherent value snapshots and requests cancellation;
        // pending native restoration retains the worker instead of faking unload.
        const begin = bind('DE_CoreMovementBegin');
        const capture = bind('DE_CoreMovementCapture');
        const readMovement = bind('DE_CoreMovementRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            core_movement_reference: true, provenance: 'mta_core_configured_movement', core_api: 4, adapter_abi: 6,
            network_active: false, input_writes: true, remote_peds_created: false });
        enterPhase('core_movement_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core movement clock');
        emit({ event: 'core_movement_reference_started', at_ms: startedAt, core_api: 4, adapter_abi: 6, sample_interval_ms: 100,
            budget_ms: 30000, readiness_budget_ms: 10000, cleanup_deadline_ms: 2000, context_source: 'engine_eligibility' });
        if (begin() !== 1) throw new Error('MTA Core configured movement worker could not start');
        let terminal = false, stopRequested = false, lastAt = startedAt, lastSequence = 0, lastElapsed = -1;
        let latest = null, samples = 0;
        const captureSample = at => {
            const captured = capture();
            if (captured !== 0 && captured !== 1) throw new Error('Core movement capture status unavailable');
            if (!captured) return false;
            const state = Array.from({ length: 96 }, (_, field) => readMovement(field));
            if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
                throw new Error('Core movement returned invalid unsigned state');
            if (state[0] !== 1 || ![1, 2, 3].includes(state[1]) || state[2] < lastSequence || state[3] < lastElapsed)
                throw new Error('Core movement publication order is invalid');
            // CLEO may sample the same protected frame twice or skip native
            // pulses. Preserve each distinct sequence once, including terminal.
            if (state[2] === lastSequence) {
                if (!latest || state.some((value, field) => value !== latest[field]))
                    throw new Error('Core movement publication changed without a new sequence');
                return true;
            }
            lastSequence = state[2]; lastElapsed = state[3]; latest = state;
            ++samples;
            emit({ event: 'core_movement_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
            return true;
        };
        try {
            while (true) {
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core movement clock');
                lastAt = at;
                if (!stopRequested) {
                    const stop = chordHeld([17, 16, 35]);
                    if (stop || !native('IS_PLAYER_PLAYING', 0)) {
                        if (cancel() !== 1) throw new Error('MTA Core movement cancellation was rejected');
                        stopRequested = true;
                        emit({ event: 'core_movement_reference_stop_requested', at_ms: at, reason: stop ? stopKey : 'loading' });
                    }
                }
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('MTA Core movement worker status unavailable');
                captureSample(at);
                if (status === 1) { terminal = true; break; }
                // DLL loading and owner cleanup may exceed CLEO's watchdog;
                // pending work always yields instead of blocking script ticks.
                wait(100);
            }
        } catch (error) {
            if (!terminal) { try { cancel(); } catch (_) {} }
            throw error;
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core movement returned invalid unsigned final state');
        const now = Date.now();
        if (!Number.isSafeInteger(now) || now < lastAt) throw new Error('Invalid Core movement clock');
        const cleanupPassed = state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === (latest === null ? 0 : latest[94]);
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const runResult = state[17] === 1 && state[16] === 0 ? 1 : 0;
        const pairZero = index => latest !== null && latest[64 + index * 2] === 0 && latest[65 + index * 2] === 0;
        const pairEqual = (left, right) => latest !== null && latest[64 + left * 2] === latest[64 + right * 2] &&
            latest[65 + left * 2] === latest[65 + right * 2];
        const passed = !stopRequested && runResult === 1 && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && cleanupPassed && state[18] === 0 &&
            latest !== null && latest[1] === 2 && latest[14] === 1 && latest[15] === 1 &&
            latest[4] === 0 && latest[88] === 15 && latest[89] === 15 && latest[90] === 1 &&
            latest[91] === 1 && latest[92] >= 1 && latest[93] === 0 && latest[94] === 1 && latest[95] === 0 &&
            latest.slice(16, 64).every(value => value === 0) && latest[12] === 0 && latest[13] === 0 &&
            pairZero(0) && pairZero(1) && !pairZero(3) && !pairZero(4) && pairEqual(3, 6) && latest[87] === 0 && latest[86] !== 0xffffffff &&
            [7, 8, 9, 10].every(pairZero);
        emit({ event: 'core_movement_reference_finished', at_ms: now, elapsed_ms: now - startedAt, state, run_result: runResult,
            passed, cleanup_passed: cleanupPassed, stop_requested: stopRequested, samples,
            full_core_ready: state[6] === 1, rendering_started: false, network_active: false,
            input_writes: true, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core configured movement reference failed; inspect its saved state');
        return;
    }
    if (MTA_CORE_INPUT_REFERENCE) {
        // The worker loads real XML records and pulses Core's existing bind
        // owner. Capture copies one publication before field reads; it never
        // exposes Core pointers, polls keyboard state in JS, or writes the pad.
        const begin = bind('DE_CoreInputBegin');
        const capture = bind('DE_CoreInputCapture');
        const readInput = bind('DE_CoreInputRead', 'X64U32');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            core_input_reference: true, provenance: 'mta_core_configured_input', core_api: 3,
            network_active: false, input_writes: false, remote_peds_created: false });
        enterPhase('core_input_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core input clock');
        emit({ event: 'core_input_reference_started', at_ms: startedAt, core_api: 3, sample_interval_ms: 100,
            budget_ms: 60000, context_source: 'assumed_on_foot', context: { in_vehicle: false, has_detonator: false,
                is_dead: false, aiming_weapon: false, entering_vehicle: false } });
        if (begin() !== 1) throw new Error('MTA Core configured input worker could not start');
        let terminal = false, stopRequested = false, lastAt = startedAt, lastSequence = 0, lastElapsed = -1;
        let latest = null, samples = 0;
        const captureSample = at => {
            const captured = capture();
            if (captured !== 0 && captured !== 1) throw new Error('Core input capture status unavailable');
            if (!captured) return false;
            const state = Array.from({ length: 64 }, (_, field) => readInput(field));
            if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
                throw new Error('Core input returned invalid unsigned state');
            if (state[0] !== 1 || ![1, 2].includes(state[1]) || state[2] < lastSequence || state[3] < lastElapsed)
                throw new Error('Core input publication order is invalid');
            // CLEO may sample the same protected frame twice or skip native
            // pulses. Preserve each distinct sequence once, including terminal.
            if (state[2] === lastSequence) {
                if (!latest || state.some((value, field) => value !== latest[field]))
                    throw new Error('Core input publication changed without a new sequence');
                return true;
            }
            lastSequence = state[2]; lastElapsed = state[3]; latest = state;
            ++samples;
            emit({ event: 'core_input_reference_sample', at_ms: at, elapsed_ms: at - startedAt, state });
            return true;
        };
        try {
            while (true) {
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core input clock');
                lastAt = at;
                if (!stopRequested) {
                    const stop = chordHeld([17, 16, 35]);
                    if (stop || !native('IS_PLAYER_PLAYING', 0)) {
                        if (cancel() !== 1) throw new Error('MTA Core input cancellation was rejected');
                        stopRequested = true;
                        emit({ event: 'core_input_reference_stop_requested', at_ms: at, reason: stop ? stopKey : 'loading' });
                    }
                }
                const status = poll();
                if (status !== 0 && status !== 1) throw new Error('MTA Core input worker status unavailable');
                captureSample(at);
                if (status === 1) { terminal = true; break; }
                // DLL loading and owner cleanup may exceed CLEO's watchdog;
                // pending work always yields instead of blocking script ticks.
                wait(100);
            }
        } catch (error) {
            if (!terminal) { try { cancel(); } catch (_) {} }
            throw error;
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core input returned invalid unsigned final state');
        const now = Date.now();
        if (!Number.isSafeInteger(now) || now < lastAt) throw new Error('Invalid Core input clock');
        const cleanupPassed = state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === 0;
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const runResult = state[17] === 1 && state[16] === 0 ? 1 : 0;
        const passed = !stopRequested && runResult === 1 && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && cleanupPassed && state[18] === 0 &&
            latest !== null && latest[1] === 2 && latest[14] === 1 && latest[15] === 1;
        emit({ event: 'core_input_reference_finished', at_ms: now, elapsed_ms: now - startedAt, state, run_result: runResult,
            passed, cleanup_passed: cleanupPassed, stop_requested: stopRequested, samples,
            full_core_ready: state[6] === 1, rendering_started: false, network_active: false,
            input_writes: false, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core configured input reference failed; inspect its saved state');
        return;
    }
    if (MTA_CORE_STARTUP_REFERENCE) {
        // Exercise Core's real entry and adapter ownership inside the verified
        // game. Result five is expected at its complete-gameplay gate; treating
        // that as a playable client would hide the remaining CGame/render work.
        const begin = bind('DE_CoreStartupBegin');
        const poll = bind('DE_CoreStartupPoll');
        const cancel = bind('DE_CoreStartupCancel');
        const read = bind('DE_CoreStartupRead', 'X64U32');
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            core_startup_reference: true, provenance: 'mta_core_de_startup', core_api: 2,
            network_active: false, input_writes: false, remote_peds_created: false });
        enterPhase('core_startup_reference');
        const startedAt = Date.now();
        if (!Number.isSafeInteger(startedAt) || startedAt < 0) throw new Error('Invalid Core startup clock');
        emit({ event: 'core_startup_reference_started', at_ms: startedAt, core_api: 2 });
        if (begin() !== 1) throw new Error('MTA Core startup worker could not start');
        let terminal = false, stopRequested = false, lastAt = startedAt;
        try {
            while (true) {
                const at = Date.now();
                if (!Number.isSafeInteger(at) || at < lastAt) throw new Error('Invalid Core startup clock');
                lastAt = at;
                if (!stopRequested) {
                    const stop = chordHeld([17, 16, 35]);
                    if (stop || !native('IS_PLAYER_PLAYING', 0)) {
                        if (cancel() !== 1) throw new Error('MTA Core startup cancellation was rejected');
                        stopRequested = true;
                        emit({ event: 'core_startup_reference_stop_requested', at_ms: at,
                            reason: stop ? stopKey : 'loading' });
                    }
                }
                const status = poll();
                if (status === 1) { terminal = true; break; }
                if (status !== 0) throw new Error('MTA Core startup worker status unavailable');
                // Native loading can exceed CLEO's two-second watchdog. The
                // bridge owns the entire Core lifecycle on one worker; this
                // loop yields and observes only completed value snapshots.
                // Cancellation still polls until owner-thread cleanup ends.
                wait(50);
            }
        } catch (error) {
            // An invalid FFI/clock result cannot authorize cached reads. Ask
            // the pinned worker to unwind without blocking script execution.
            if (!terminal) { try { cancel(); } catch (_) {} }
            throw error;
        }
        const state = Array.from({ length: 19 }, (_, field) => read(field));
        if (!state.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff))
            throw new Error('Core startup returned invalid unsigned state');
        const now = Date.now();
        if (!Number.isSafeInteger(now) || now < lastAt) throw new Error('Invalid Core startup clock');
        const cleanupPassed = state[7] === 1 && state[13] === 1 && state[14] === 0 && state[15] === 0;
        const expected = [1, 5, 6, 97, 0, 0, 0, 1, 3, 4, 5];
        const runResult = state[17] === 1 && state[16] === 0 ? 1 : 0;
        const passed = !stopRequested && runResult === 1 && expected.every((value, field) => state[field] === value) &&
            state[11] <= 3 && state[12] <= 3 && (state[12] & ~state[11]) === 0 && cleanupPassed && state[18] === 0;
        emit({ event: 'core_startup_reference_finished', at_ms: now, elapsed_ms: now - startedAt, run_result: runResult,
            state, passed, cleanup_passed: cleanupPassed, stop_requested: stopRequested,
            full_core_ready: state[6] === 1, rendering_started: false,
            network_active: false, input_writes: false, remote_peds_created: false });
        if (!passed) throw new Error('MTA Core startup reference failed; inspect its saved state');
        return;
    }
    if (MTA_NATIVE_MOVEMENT_TRIAL) {
        const reader = { begin: bind('DE_MtaMovementBegin'), submit: bind('DE_MtaMovementSubmit'),
            capture: bind('DE_MtaMovementCapture'), read: bind('DE_MtaMovementRead', 'X64U32'), end: bind('DE_MtaMovementEnd') };
        const game = { stopRequested: () => chordHeld([17, 16, 35]), isReady: () => native('IS_PLAYER_PLAYING', 0),
            localPed: () => native('GET_PLAYER_CHAR', 0), doesPedExist: handle => native('DOES_CHAR_EXIST', handle),
            readVelocity: handle => native('GET_CHAR_VELOCITY', handle),
            readTransform: handle => ({ ...native('GET_CHAR_COORDINATES', handle), heading: native('GET_CHAR_HEADING', handle) }) };
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            native_movement_trial: true, provenance: 'mta_game_de_scoped_local_movement', adapter_abi: 6,
            network_active: false, input_writes: true, remote_peds_created: false });
        controller = new MtaNativeMovementTrialController(game, reader, { log: emit, stopReason: stopKey });
        enterPhase('controller_run');
        while (controller.running) { controller.tick(Date.now()); if (controller.running) wait(50); }
        return;
    }
    if (MTA_NATIVE_PAD_REFERENCE) {
        const nativePadRead = bind('DE_NativePadRead', 'X64U32');
        const nativeDeviceRead = bind('DE_NativeDeviceRead', 'X64U32');
        const resetAddress = library.getProcedure('DE_NativePadReset');
        if (!Number.isSafeInteger(resetAddress) || resetAddress <= 0) throw new Error('Missing bridge procedure: DE_NativePadReset');
        const reader = {
            bind: bind('DE_NativePadBind'), capture: bind('DE_NativePadCapture'),
            read: (pad, which, index) => nativePadRead(pad, which, index),
            readDevice: index => nativeDeviceRead(index),
            reset: () => Memory.CallFunction(resetAddress, false, 0)
        };
        const game = {
            stopRequested: () => chordHeld([17, 16, 35]),
            isReady: () => native('IS_PLAYER_PLAYING', 0),
            localPed: () => native('GET_PLAYER_CHAR', 0),
            doesPedExist: handle => native('DOES_CHAR_EXIST', handle),
            readVelocity: handle => native('GET_CHAR_VELOCITY', handle),
            readTransform: handle => ({ ...native('GET_CHAR_COORDINATES', handle), heading: native('GET_CHAR_HEADING', handle) })
        };
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            native_pad_reference: true, provenance: 'mta_game_de_native_pad_reader',
            network_active: false, input_writes: false, remote_peds_created: false });
        controller = new MtaNativePadReferenceController(game, reader, { log: emit, stopReason: stopKey });
        enterPhase('controller_run');
        while (controller.running) {
            controller.tick(Date.now());
            if (controller.running) wait(50);
        }
        return;
    }
    if (INPUT_REFERENCE) {
        // Keep this probe before transport bindings and provide only native
        // reads. Canonical state publication changes our C++ snapshots, not
        // GTA's pad, player tasks, physical velocity, or local-player ownership.
        const begin = bind('DE_ControllerBegin'), set = bind('DE_ControllerSet'), commit = bind('DE_ControllerCommit');
        const read = bind('DE_ControllerRead', 'X64U32');
        const currentMask = bind('DE_ControllerCurrentMask', 'X64U32');
        const previousMask = bind('DE_ControllerPreviousMask', 'X64U32');
        const resetAddress = library.getProcedure('DE_ControllerReset');
        if (!Number.isSafeInteger(resetAddress) || resetAddress <= 0) throw new Error('Missing bridge procedure: DE_ControllerReset');
        const canonical = { begin, set, commit, currentMask, previousMask,
            read: (which, index) => {
                const bits = read(which, index);
                if (!Number.isInteger(bits) || bits < 0 || bits > 0xffffffff)
                    throw new Error('Canonical controller returned invalid unsigned readback');
                return bits | 0;
            },
            reset: () => Memory.CallFunction(resetAddress, false, 0) };
        const localReads = {
            stopRequested: () => chordHeld([17, 16, 35]),
            isReady: () => native('IS_PLAYER_PLAYING', 0),
            localPed: () => native('GET_PLAYER_CHAR', 0),
            doesPedExist: handle => native('DOES_CHAR_EXIST', handle),
            readPadState: index => native('GET_PAD_STATE', 0, index),
            readVelocity: handle => native('GET_CHAR_VELOCITY', handle),
            readTransform: handle => ({ ...native('GET_CHAR_COORDINATES', handle), heading: native('GET_CHAR_HEADING', handle) })
        };
        emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
            definitions: String(CLEO.apiVersion), mode: MODE, endpoint: null, stop_key: stopKey,
            native_input_reference: true, network_active: false, input_writes: false, remote_peds_created: false });
        controller = new NativeInputReferenceController(localReads, canonical, { log: emit, stopReason: stopKey });
        enterPhase('controller_run');
        while (controller.running) {
            controller.tick(Date.now());
            if (controller.running) wait(50);
        }
        return;
    }
    // BindRuntime pins the library because CLEO holds a callback into it.
    // Do not free it while those callbacks can still execute. No JS buffer
    // allocations or classic game pointers are needed by this integer ABI.
    const connect = bind('DE_ConnectLocal');
    const pump = bind('DE_Pump');
    const localId = bind('DE_LocalPlayerId', 'X64U32');
    const submit = bind('DE_SubmitTransformBits');
    const playerCount = bind('DE_PlayerCount', 'X64U32');
    const component = bind('DE_ReadPlayerComponent', 'X64U32');
    const disconnectAddress = library.getProcedure('DE_Disconnect');
    if (!Number.isSafeInteger(disconnectAddress) || disconnectAddress <= 0) throw new Error('Missing DE_Disconnect');
    // QuickJS distinguishes signed integer values from floating-point values.
    // Negative coordinates have unsigned IEEE bits above INT32_MAX. Use a
    // standard JS DataView and signed bits so CLEO's integer FFI accepts them;
    // the native uint32_t argument preserves the identical low 32 bits.
    const floatView = new DataView(new ArrayBuffer(4));
    const floatBits = value => { floatView.setFloat32(0, value, true); return floatView.getInt32(0, true); };
    const fromBits = bits => { floatView.setUint32(0, bits, true); return floatView.getFloat32(0, true); };
    emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), host_version: String(CLEO.hostVersion),
        definitions: String(CLEO.apiVersion), mode: MODE, endpoint: GAIT_REFERENCE ? null : '127.0.0.1:22040', stop_key: stopKey,
        ...(GAIT_REFERENCE ? { native_gait_reference: true, network_active: false } : {}),
        ...(GAIT_RATE ? { matched_gait_rate: true } : {}),
        ...(GAIT_ROOT_LOCK ? { horizontal_walk_root_lock: true } : {}) });
    const transport = {
        connect: nonce => connect(nonce) === 1,
        pump: () => pump() === 1,
        localId,
        submit: value => submit(floatBits(value.x), floatBits(value.y), floatBits(value.z), floatBits(value.heading)) === 1,
        players: () => {
            const count = playerCount();
            if (!Number.isInteger(count) || count < 0 || count > 16) throw new Error('Bridge returned an invalid player count');
            const players = [];
            for (let index = 0; index < count; ++index) players.push({ id: component(index, 0),
                x: fromBits(component(index, 1)), y: fromBits(component(index, 2)),
                z: fromBits(component(index, 3)), heading: fromBits(component(index, 4)) });
            return players;
        },
        disconnect: () => Memory.CallFunction(disconnectAddress, false, 0)
    };
    const game = {
        // F11 already toggles the game's fullscreen state. A separate chord
        // prevents that normal action from stopping the adapter. CLEO's
        // IS_KEY_PRESSED reports held keys; its edge-only IS_KEY_DOWN could
        // miss a press between ticks. These reads consume no input.
        stopRequested: () => chordHeld([17, 16, 35]),
        isReady: () => native('IS_PLAYER_PLAYING', 0),
        localPed: () => native('GET_PLAYER_CHAR', 0),
        doesPedExist: handle => native('DOES_CHAR_EXIST', handle),
        readTransform: handle => ({ ...native('GET_CHAR_COORDINATES', handle), heading: native('GET_CHAR_HEADING', handle) }),
        requestModel: model => native('REQUEST_MODEL', model),
        hasModelLoaded: model => native('HAS_MODEL_LOADED', model),
        createPed: (model, value) => native('CREATE_CHAR', 4, model, value.x, value.y, value.z),
        makeRemoteInert: handle => {
            native('CLEAR_CHAR_TASKS', handle);
            native('TASK_TOGGLE_PED_THREAT_SCANNER', handle, false, false, false);
            native('FREEZE_CHAR_POSITION', handle, true);
            native('SET_CHAR_COLLISION', handle, false);
            native('SET_CHAR_PROOFS', handle, true, true, true, true, true);
        },
        movePed: (handle, value) => {
            // Received positions come from GET_CHAR_COORDINATES. The no-offset
            // setter places the body center rather than adding a feet offset;
            // actual DE placement still needs readback and visual validation.
            native('SET_CHAR_COORDINATES_NO_OFFSET', handle, value.x, value.y, value.z);
            native('SET_CHAR_HEADING', handle, value.heading);
        },
        playRemoteAnimation: (handle, clip) => {
            // PED is built in. Its documented lifecycle forbids removal;
            // releasing it can crash the game. Only the owned NPC gets tasks.
            // Replication owns the body position. Classic animation processing
            // can leave unextracted root translation in the rendered pose;
            // these supported DE flags are an opt-in test of that explanation,
            // not a claim that coordinate readback proves visual continuity.
            const lockHorizontal = GAIT_ROOT_LOCK && clip === 'Walk_civi';
            native('TASK_PLAY_ANIM', handle, clip, 'PED', 4.0, true, lockHorizontal, lockHorizontal, false, -1);
            if (GAIT_ROOT_LOCK) emit({ event: 'remote_animation_root_policy', ped: handle, clip,
                lock_x: lockHorizontal, lock_y: lockHorizontal, sample_at_ms: Date.now() });
        },
        readRemoteAnimation: (handle, clip) => {
            // The phase getter requires an existing association. Both native
            // queries accept only the handle and clip, without an IFP argument.
            const playing = native('IS_CHAR_PLAYING_ANIM', handle, clip);
            if (typeof playing !== 'boolean') throw new Error('Invalid native animation condition');
            return { playing, time: playing ? native('GET_CHAR_ANIM_CURRENT_TIME', handle, clip) : null };
        },
        prepareReferencePed: (handle, value) => {
            // This initial body-center placement is the last external pose
            // write. Collision and native locomotion must drive every measured
            // step; the frozen multiplayer proxy would give a false reference.
            native('SET_CHAR_COORDINATES_NO_OFFSET', handle, value.x, value.y, value.z);
            native('SET_CHAR_HEADING', handle, value.heading);
            native('CLEAR_CHAR_TASKS', handle);
            native('TASK_TOGGLE_PED_THREAT_SCANNER', handle, false, false, false);
            native('SET_CHAR_PROOFS', handle, true, true, true, true, true);
            native('SET_CHAR_COLLISION', handle, true);
            native('FREEZE_CHAR_POSITION', handle, false);
        },
        walkReferencePed: (handle, value) => {
            // MoveState.Walk is 4 in the pinned DE enum. A single finite task
            // leaves both movement and gait selection to the game engine.
            native('TASK_GO_STRAIGHT_TO_COORD', handle, value.x, value.y, value.z, 4, 10000);
        },
        setRemoteAnimationRate: (handle, clip, rate) => {
            // The measured native travel speed gives this multiplier a local
            // reference. An association must be observed playing before the
            // controller calls this setter; later phase reads verify its effect.
            native('SET_CHAR_ANIM_SPEED', handle, clip, rate);
        },
        deletePed: handle => native('DELETE_CHAR', handle),
        releaseModel: model => native('MARK_MODEL_AS_NO_LONGER_NEEDED', model)
    };
    // Keep input arguments inside QuickJS's signed integer range as well.
    const nonce = Math.floor(Math.random() * 0x7ffffffe) + 1;
    controller = GAIT_REFERENCE ? new NativeGaitReferenceController(game, { log: emit, stopReason: stopKey })
        : new AdapterController(game, transport, { mode: MODE, nonce, log: emit, stopReason: stopKey,
            renderSmoothing: MODE === 'online', gaitProbe: MODE === 'online', gaitRate: GAIT_RATE });
    enterPhase('controller_run');
    // Hot reloading this file is unsupported: CLEO does not document a forced
    // script-unload cleanup callback. Stop with Ctrl+Shift+End before editing
    // or removal.
    while (controller.running) {
        controller.tick(Date.now());
        // The controller gates bridge work at 50 ms while online presentation
        // advances more often. Manual activation and smoke retain their 50 ms
        // yield; only an active online session takes the shorter display tick.
        if (controller.running) wait(MODE === 'online' ? 16 : 50);
    }
}

// The script transports commands and copied evidence only. Core owns every
// view and its native cleanup; a hidden view never implies a stopped session.
function validateMtaLocalInputRuntimeSample(values) {
    const flags = [3, 4, 5, 8, 9, 10, 17, 18, 19, 20, 21, 23, 26];
    if (values.length !== 32 || values.some(value => !Number.isInteger(value) || value < 0 || value > 0xffffffff) ||
        values[0] !== 1 || values[1] < 1 || values[1] > 6 || !values[2] || flags.some(field => values[field] > 1) ||
        values[11] > 7 || ![0, 500].includes(values[12]) || values[22] > 11 || (values[20] && values[21]))
        throw new Error('Invalid MTA local-input runtime report');
    if (values[8] && (![3, 4, 5, 9, 17, 19, 23, 26].every(field => values[field] === 1) ||
        values[10] || values[11] || !(values[6] || values[7]) || values[12] !== 500 || values[1] !== 3))
        throw new Error('MTA local-input runtime claimed unqualified active input');
    if (values[1] === 5 && (!values[20] || values[21]))
        throw new Error('MTA local-input runtime lost its pending cleanup owner');
    if (values[21] && ([8, 9, 20].some(field => values[field]) ||
        (values[5] && (!values[18] || !values[27] || ((values[6] || values[7]) && (!values[10] || !values[11]))))))
        throw new Error('MTA local-input runtime claimed cleanup before native retirement');
    return values;
}

function openBridge() {
    if (!Memory.Fn || typeof DataView !== 'function') throw new Error('CLEO x64 memory helpers are unavailable');
    enterPhase('bridge_load');
    const library = DynamicLibrary.Load('./de_client_bridge.dll');
    if (!library) throw new Error('The standalone x64 bridge could not be loaded');
    enterPhase('bridge_loaded');
    const bind = (name, method = 'X64I32') => {
        const address = library.getProcedure(name);
        if (!Number.isSafeInteger(address) || address <= 0) throw new Error('Missing bridge procedure: ' + name);
        return Memory.Fn[method](address, false);
    };
    return { library, bind };
}

function readLocalPlayerWords(floatWord) {
    try {
        if (!native('IS_PLAYER_PLAYING', 0)) return null;
        const handle = native('GET_PLAYER_CHAR', 0);
        if (!Number.isInteger(handle) || handle <= 0 || handle > 0x7fffffff || !native('DOES_CHAR_EXIST', handle)) return null;
        const model = native('GET_CHAR_MODEL', handle);
        if (!Number.isInteger(model) || model < 0 || model > 0x7fffffff) return null;
        const position = native('GET_CHAR_COORDINATES', handle);
        const heading = native('GET_CHAR_HEADING', handle);
        const velocity = native('GET_CHAR_VELOCITY', handle);
        const values = [position.x, position.y, position.z, heading, velocity.x, velocity.y, velocity.z];
        if (!values.every(value => Number.isFinite(value) && Number.isFinite(Math.fround(value)))) return null;
        // A player or skin replacement invalidates the entire observation.
        if (!native('IS_PLAYER_PLAYING', 0) || native('GET_PLAYER_CHAR', 0) !== handle ||
            !native('DOES_CHAR_EXIST', handle) || native('GET_CHAR_MODEL', handle) !== model) return null;
        return [handle, model, ...values.map(value => {
            floatWord.setFloat32(0, value, true);
            return floatWord.getInt32(0, true);
        })];
    } catch (_) {
        // A mission query can become unavailable between two reads.
        return null;
    }
}

function localPlayerPublisher(bind, optional = false) {
    let publish, delivered;
    try {
        publish = bind('DE_LocalPlayerPublishV1');
        delivered = bind('DE_LocalPlayerDeliveredV1', 'X64U32');
    } catch (error) {
        if (optional) return null;
        throw error;
    }
    const floatWord = new DataView(new ArrayBuffer(4));
    const pending = new Map();
    let sequence = 0, lastPublication = null, lastDelivery = null;
    let lastReceipt = 0, firstDelivery = null, sustained = false;
    return generation => {
        const receipt = delivered(generation | 0);
        if (!Number.isInteger(receipt) || receipt < 0 || receipt > 0xffffffff) throw new Error('Invalid local player delivery receipt');
        const received = receipt > lastReceipt ? pending.get(receipt) : null;
        lastReceipt = Math.max(lastReceipt, receipt);
        if (received) {
            const at = Date.now();
            const available = received.handle !== 0;
            if (received.key !== lastDelivery) {
                emit({ event: 'frontend_local_player_delivered', generation, sequence: receipt, delivered_at_ms: at,
                    available, local_ped_handle: received.handle, model_id: received.model });
                lastDelivery = received.key;
            }
            if (!available) firstDelivery = null;
            else if (!sustained && Number.isSafeInteger(at) && at >= 0) {
                if (!firstDelivery) firstDelivery = { sequence: receipt, at };
                else if (received.publishedAt - firstDelivery.at >= 60000 && at >= received.publishedAt) {
                    emit({ event: 'frontend_local_player_sustained_delivery', generation, first_sequence: firstDelivery.sequence,
                        first_delivered_at_ms: firstDelivery.at, sequence: receipt, published_at_ms: received.publishedAt,
                        delivered_at_ms: at, available, local_ped_handle: received.handle, model_id: received.model });
                    sustained = true;
                }
            }
        }
        sequence = Math.max(sequence, receipt); // Allow a reloaded script to resume the same generation.
        if (sequence === 0xffffffff) throw new Error('Local player sample sequence exhausted');
        const words = readLocalPlayerWords(floatWord);
        const publishedAt = Date.now();
        const accepted = publish(generation | 0, ++sequence | 0, ...(words || [0, 0, 0, 0, 0, 0, 0, 0, 0]));
        if (accepted !== 0 && accepted !== 1) throw new Error('Invalid local player publication status');
        const status = accepted === 0 ? 'rejected' : words ? 'observed' : 'unavailable';
        if (status !== lastPublication) {
            emit({ event: 'frontend_local_player_publication', generation, sequence, status });
            lastPublication = status;
        }
        if (accepted) {
            const handle = words ? words[0] : 0, model = words ? words[1] : 0;
            pending.set(sequence, { key: handle + '/' + model, handle, model, publishedAt });
            if (pending.size > 32) pending.delete(pending.keys().next().value);
        }
    };
}

function runFrontendRuntime(bind, chordHeld, stopKey, localInput = false, bindingPersistence = false) {
    if (bindingPersistence && !localInput) throw new Error('Saved bindings require the configured local-input runtime');
    const version = bind('DE_FrontendRuntimeApiVersionV1', 'X64U32');
    const start = bind(bindingPersistence ? 'DE_LocalInputRuntimeStartPersistentV1' :
        localInput ? 'DE_LocalInputRuntimeStartV1' : 'DE_FrontendRuntimeStartV1', 'X64U32');
    const command = bind('DE_FrontendRuntimeCommandV1');
    const heartbeat = bind('DE_FrontendRuntimeHeartbeatV1');
    const poll = bind('DE_FrontendRuntimePollV1');
    const capture = bind('DE_FrontendRuntimeCaptureV1');
    const read = bind('DE_FrontendRuntimeReadV1', 'X64U32');
    const localCapture = localInput ? bind('DE_LocalInputRuntimeCaptureV1') : null;
    const localRead = localInput ? bind('DE_LocalInputRuntimeReadV1', 'X64U32') : null;
    const publishPlayer = localPlayerPublisher(bind, !localInput);
    if (version() !== 1) throw new Error('MTA frontend runtime API1 is required');
    if (localInput && bind('DE_LocalInputRuntimeApiVersionV1', 'X64U32')() !== 1)
        throw new Error('MTA local-input runtime API1 is required');
    const schema = 'mta_frontend_runtime_v1';
    const unsigned = values => values.every(value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff);
    const range = (first, end) => Array.from({ length: end - first }, (_, index) => first + index);
    const equalPair = (values, first, second) => values[first] === values[second] && values[first + 1] === values[second + 1];
    const nonzeroPair = (values, first) => values[first] !== 0 || values[first + 1] !== 0;
    const retiredView = view => view.every(value => value === 0) ||
        (view[0] === 1 && view[1] === 2 && view[6] === 1 && view[256] === 1 && view[85] === 0 &&
            [5, 41, 43, 49, 50, 51, 59, 72, 75, 76, 77, 162, 169, 170, 208, 209, 210, 211, 222, 223, 239, 243, 262].every(field => !view[field]) &&
            [9, 39, 78, 79, 80, 238].every(field => view[field] === 1) && (!view[161] || view[171] === 1) &&
            equalPair(view, 214, 220) &&
            (view.slice(96, 128).every(value => !value) || (view[96] === 1 && view[97] === 4 && view[113] === 1 && [102, 112, 115, 116, 117].every(field => !view[field]))) &&
            (view.slice(128, 160).every(value => !value) || (view[128] === 1 && [0, 4].includes(view[129]) && view[149] === 1 && [132, 133, 136, 137, 138, 150, 151, 156].every(field => !view[field]))) &&
            (view.slice(176, 208).every(value => !value) || (view[176] === 1 && [0, 4].includes(view[177]) && view[190] === 1 && [186, 191, 197].every(field => !view[field]))) &&
            range(270, 288).every(field => !view[field]));
    // A failed workload can still retire cleanly. Both terminal labels need
    // the real stopped Core sample, rather than flags beside an old Hidden read.
    const retiredCore = values => {
        const core = values.slice(64, 128);
        return values[26] === 4 && values[28] === 0 && core[1] === 4 && core[3] === 1 && core[14] === 1 &&
            core[23] === 1 && core[33] === 5 && core[57] === 1 &&
            [5, 6, 8, 9, 10, 11, 12, 13, 15, 16, 17, 38, 39, 40, 41, 42, 50, 56].every(field => !core[field]);
    };
    const validate = (values, previous, generation) => {
        if (!unsigned(values) || values.length !== 416 || values[0] !== 1 || values[1] < 1 || values[1] > 9 ||
            values[5] !== generation || values[6] !== 0 || !values[7] || values[19] !== 1000 ||
            values[50] !== 500 || values[51] !== 500 || range(52, 64).some(field => values[field]) ||
            values[10] > 3 || values[12] > 3 || values[13] > 3 || values[15] > 3 || values[26] > 4 ||
            values[28] > 5 || values[29] > 5 || values[36] > 14 || values[37] > 5 ||
            [16, 18, 30, 31, 32, 33, 34, 35, 39, 40, 41, 44, 45].some(field => values[field] > 1) ||
            values[11] > values[9] || values[14] > values[9] || values[23] > values[22] ||
            (values[33] && values[34])) throw new Error('Invalid frontend runtime ownership report');
        if (previous && (values[3] < previous[3] || (values[3] === previous[3] && values[2] < previous[2]) ||
            values[4] < previous[4] || [9, 11, 22, 23, 24, 25, 27, 38, 46, 47, 48].some(field => values[field] < previous[field]) ||
            values[21] < previous[21] || (values[21] === previous[21] && values[20] < previous[20]) ||
            (previous[32] && !values[32]) ||
            values[7] !== previous[7] || (previous[8] && values[8] !== previous[8])))
            throw new Error('Frontend runtime publication moved backwards or changed owner');
        if (previous && values[2] === previous[2] && values[3] === previous[3] && values.some((value, field) => value !== previous[field]))
            throw new Error('Frontend runtime changed without a publication');
        const core = values.slice(64, 128), view = values.slice(128);
        if (!values[26]) {
            if (core.some(Boolean)) throw new Error('Frontend runtime has an unqualified Core sample');
        } else {
            if (core[0] !== 1 || core[32] !== 1 || !core[2] || core[2] !== core[34] || core[2] !== values[8] ||
                !nonzeroPair(core, 35) || core[1] < 1 || core[1] > 5 || core[33] < 1 || core[33] > 6 ||
                [18, 19, 20, ...range(24, 32), 59, 60, 61, 62, 63].some(field => core[field]) ||
                [37, 38, 39, 40, 41, 42, 50, 51, 55, 56, 57].some(field => core[field] > 1))
                throw new Error('Invalid retained MTA Core runtime sample');
            if (previous && previous[26] && (core[35] !== previous[99] || core[36] !== previous[100] || core[2] !== previous[66]))
                throw new Error('Frontend runtime replaced its retained Core session');
            if (previous && previous[26] && ([43, 44, 45, 46, 47].some(field => core[field] < previous[64 + field]) ||
                core[49] < previous[113] || (core[49] === previous[113] && core[48] < previous[112])))
                throw new Error('Frontend runtime Core view history moved backwards');
        }
        if (view.some(Boolean) && (view[0] !== 1 || view[256] !== 1 || range(270, 288).some(field => view[field]) ||
            view[257] !== values[20] || view[258] !== values[21] || view[266] !== 500 || view[265] !== 1000 ||
            view[85] !== 0 || view[244] || view[245] || ((view[57] || view[232]) && !values[32])))
            throw new Error('Invalid frontend runtime view sample');
        if (values[1] === 2) {
            if (![1, 3].includes(values[26]) || core[1] !== 2 || core[33] !== 2 ||
                [3, 4, 5, 23, 37, 38, 39, 40, 41, 42, 51].some(field => core[field] !== 1) ||
                [8, 9, 10, 11, 12, 13, 14, 15, 50, 56, 57].some(field => core[field]) ||
                core[55] !== (bindingPersistence ? 0 : 1) || core[44] !== 1 ||
                core[43] < 1 || core[43] !== core[45] || (!bindingPersistence && core[43] !== 1) || core[46] !== core[47] ||
                core[48] !== values[20] || core[49] !== values[21] || core[47] !== values[23] ||
                !values[30] || !values[31] || values[33] || !values[44] || !retiredView(view))
                throw new Error('Frontend runtime claimed Hidden before view retirement');
        }
        if (values[1] === 4 && (values[26] !== 2 || !values[24] || values[13] !== 1 ||
            view[1] !== 1 || view[96] !== 1 || view[97] !== 2 || !view[99] ||
            // The active GUI owner owes retirement until its workload ends.
            // CleanupPending is therefore required here; only a retired view
            // may clear it and publish CleanupComplete.
            ![5, 100, 161, 162, 208, 210, 232, 236, 237, 259, 262].every(field => view[field] === 1) ||
            [6, 171, 172, 238].some(field => view[field]) || !view[68] || !view[70]))
            throw new Error('Frontend runtime acknowledged Show before input/cursor/render admission');
        if (values[1] === 7 && (!values[34] || values[33] || values[30] || values[31] ||
            !values[39] || !values[40] || !values[41] || !retiredCore(values) ||
            values[14] || values[15] || !retiredView(view)))
            throw new Error('Frontend runtime claimed Stopped before owner retirement');
        return values;
    };
    enterPhase('frontend_runtime');
    emit({ event: 'adapter_start', host: HOST, cleo: String(CLEO.version), mode: MODE, endpoint: null,
        frontend_runtime: true, runtime_api: 1, adapter_abi: 6, local_input: localInput, binding_persistence: bindingPersistence,
        local_input_api: localInput ? 1 : 0, network_active: false, gameplay_ready: false, full_mta_ready: false });
    const generation = start();
    if (!Number.isInteger(generation) || generation < 1 || generation > 0xffffffff) throw new Error('MTA frontend runtime could not start');
    let latest = null, lastAt = null, nextEmitAt = 0, sequence = 0, pendingSequence = 0, pendingCommand = 0, iteration = 0, forceCapture = true;
    let lastKeyMask = -1, latestLocal = null, localSamples = 0, nextLocalEmitAt = 0, localActiveObserved = false, everLocalConfigured = false;
    let desiredVisible = true, toggleDown = false, stopRequested = false, stopAccepted = false, hostLost = false;
    let sessionError = null, samples = 0, terminal = false, deferredAction = 0, deferredAttempts = 0;
    const stop = reason => {
        stopRequested = true;
        if (stopAccepted || hostLost) return;
        if (sequence === 0xffffffff || command(generation, ++sequence, 3) !== 1) {
            // Ceasing the independent heartbeat also revokes a command path
            // that cannot acknowledge Stop. Core still owns retirement.
            hostLost = true;
            emit({ event: 'frontend_runtime_stop_rejected', schema, generation, reason });
            return;
        }
        stopAccepted = true;
        emit({ event: 'frontend_runtime_stop_requested', schema, generation, sequence, reason });
    };
    emit({ event: 'frontend_runtime_started', schema, generation, fields: 416, core_fields: 64, view_fields: 288,
        local_input: localInput, binding_persistence: bindingPersistence,
        local_input_api: localInput ? 1 : 0, local_input_fields: localInput ? 32 : 0,
        maximum_duration_ms: 0, display_duration_ms: 0, host_heartbeat_budget_ms: 1000,
        native_heartbeat_budget_ms: 500, cursor_heartbeat_budget_ms: 500, clock_started: false, network_active: false, full_mta_ready: false });
    while (true) {
        ++iteration;
        let status = 0;
        try {
            // Retirement polls and the independently timed native host lease
            // precede script input/date sampling, even after a script error.
            status = poll();
            if (status !== 0 && status !== 1) throw new Error('Frontend runtime worker status unavailable');
            terminal = status === 1;
            if (!terminal && !hostLost && heartbeat(generation) !== 1) {
                hostLost = true;
                emit({ event: 'frontend_runtime_host_heartbeat_rejected', schema, generation });
            }
            let sampled = false, transition = false, localSampled = false;
            // Read terminal ownership before consulting Date or physical keys.
            // A bad script clock must not discard the final native retirement.
            if (terminal || forceCapture || iteration % 2 === 0) {
                const captured = capture();
                if (captured !== 0 && captured !== 1) throw new Error('Frontend runtime capture status unavailable');
                if (captured) {
                    const values = validate(Array.from({ length: 416 }, (_, field) => read(field)), latest, generation);
                    transition = !latest || [1, 9, 11, 13, 23, 26, 33, 34, 36, 45, 46, 47].some(field => values[field] !== latest[field]);
                    if (latest) {
                        // GUI retirement can arrive after a Hide command and a
                        // newer F9 reopen request. Preserve that newer intent;
                        // ordinary GUI closing and focus loss still hide the view.
                        const focusHidden = values[46] > latest[46];
                        const guiHidden = values[47] > latest[47];
                        const reopenQueued = pendingSequence && pendingCommand === 2 && desiredVisible;
                        if (focusHidden || (guiHidden && !reopenQueued)) desiredVisible = false;
                    }
                    latest = values; sequence = Math.max(sequence, values[9]); ++samples;
                    if (pendingSequence && values[11] >= pendingSequence) { pendingSequence = 0; pendingCommand = 0; }
                    forceCapture = false; sampled = true;
                } else if (terminal) throw new Error('Frontend runtime terminal evidence unavailable');
                if (localInput) {
                    const localCaptured = localCapture();
                    if (localCaptured !== 0 && localCaptured !== 1) throw new Error('MTA local-input capture status unavailable');
                    if (localCaptured) {
                        const values = validateMtaLocalInputRuntimeSample(Array.from({ length: 32 }, (_, field) => localRead(field)));
                        if ((latestLocal && values[2] !== latestLocal[2]) || (latest && latest[8] && values[2] !== latest[8]))
                            throw new Error('MTA local-input runtime replaced its retained owner');
                        localSampled = !latestLocal || [1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 15, 16, 17, 18, 20, 21, 22, 23, 24, 25, 26]
                            .some(field => values[field] !== latestLocal[field]);
                        latestLocal = values; ++localSamples;
                        localActiveObserved = localActiveObserved || values[8] === 1;
                        everLocalConfigured = everLocalConfigured || values[3] === 1;
                    } else if (terminal) throw new Error('MTA local-input terminal evidence unavailable');
                }
            }
            const at = Date.now();
            if (!Number.isSafeInteger(at) || at < 0 || (lastAt !== null && at < lastAt)) throw new Error('Invalid frontend runtime script clock');
            lastAt = at;
            if (localInput && latestLocal && (localSampled || terminal || at >= nextLocalEmitAt)) {
                emit({ event: 'frontend_local_input_runtime_sample', schema: 'mta_local_input_runtime_v1', generation,
                    at_ms: at, values: latestLocal, network_active: false, gameplay_ready: false, full_mta_ready: false });
                nextLocalEmitAt = at + 1000;
            }
            if (sampled && (transition || terminal || at >= nextEmitAt)) {
                emit({ event: 'frontend_runtime_sample', schema, generation, at_ms: at, values: latest,
                    desired_visible: desiredVisible, pending_sequence: pendingSequence, pending_command: pendingCommand,
                    toggle_down: toggleDown, keys_mask: lastKeyMask < 0 ? null : lastKeyMask });
                nextEmitAt = at + 1000;
            }
            if (terminal) break;
            if (chordHeld([17, 16, 35])) stop(stopKey);
            if (publishPlayer && !stopRequested && !hostLost) publishPlayer(generation);
            const keys = [17, 16, 120].map(key => native('IS_KEY_PRESSED', key));
            // F9 is the trigger. Its release must rearm the chord even when
            // Ctrl/Shift stay held, without retriggering a held F9 when only
            // those modifiers are released and pressed again.
            if (!keys[2]) toggleDown = false;
            let toggled = false;
            if (!toggleDown && keys.every(Boolean)) {
                toggleDown = true;
                if (!stopRequested) { desiredVisible = !desiredVisible; toggled = true; }
            }
            const keyMask = keys.reduce((mask, held, bit) => mask | (held ? 1 << bit : 0), 0);
            if (keyMask !== lastKeyMask || toggled) {
                // Record only the three activation keys, on state changes.
                // This distinguishes a missing chord from an intent/command
                // handoff failure without sampling other player keystrokes.
                emit({ event: 'frontend_runtime_hotkey', schema, generation, at_ms: at,
                    keys_mask: keyMask, previous_keys_mask: lastKeyMask < 0 ? null : lastKeyMask,
                    trigger_down: toggleDown, full_chord: keys.every(Boolean), toggle_accepted: toggled,
                    desired_visible: desiredVisible, pending_sequence: pendingSequence, pending_command: pendingCommand,
                    worker_phase: latest ? latest[1] : 0, publication_low: latest ? latest[2] : 0,
                    publication_high: latest ? latest[3] : 0, stop_requested: stopRequested,
                    clock_started: false, network_active: false, gameplay_ready: false, full_mta_ready: false });
                lastKeyMask = keyMask;
            }
            if (!stopRequested && latest && !pendingSequence && !latest[14] && [2, 4].includes(latest[1])) {
                const action = latest[1] === 2 && desiredVisible ? 1 : latest[1] === 4 && !desiredVisible ? 2 : 0;
                if (!action || action !== deferredAction) { deferredAction = action; deferredAttempts = 0; }
                if (action && (!deferredAttempts || sampled)) {
                    if (sequence === 0xffffffff) throw new Error('Frontend runtime command sequence exhausted');
                    const nextSequence = sequence + 1;
                    const admitted = command(generation, nextSequence, action);
                    // The nonblocking native cache may briefly refuse admission
                    // during publication. Keep intent and the unused sequence,
                    // then require a fresh coherent capture before a bounded retry.
                    forceCapture = true;
                    if (admitted === 0) {
                        if (++deferredAttempts >= 3) throw new Error('Frontend runtime view command was rejected');
                    } else if (admitted !== 1) {
                        throw new Error('Frontend runtime view command status unavailable');
                    } else {
                        sequence = nextSequence; pendingSequence = sequence; pendingCommand = action;
                        deferredAction = 0; deferredAttempts = 0;
                        emit({ event: 'frontend_runtime_command', schema, generation, sequence, command: action });
                        // Keep the copied publication immutable while awaiting its acknowledgement.
                    }
                }
            } else { deferredAction = 0; deferredAttempts = 0; }
        } catch (error) {
            sessionError = sessionError || String(error);
            try { stop('script_error'); } catch (_) { hostLost = true; }
            if (terminal) break;
        }
        try { wait(50); }
        catch (error) { sessionError = sessionError || String(error); try { stop('wait_error'); } catch (_) { hostLost = true; } }
    }
    const localCleanupPassed = !localInput || (latestLocal !== null && latestLocal[1] === 1 &&
        [3, 4, 8, 9, 20].every(field => latestLocal[field] === 0) && latestLocal[21] === 1 &&
        (latestLocal[18] === 1 || !everLocalConfigured));
    const cleanupPassed = localCleanupPassed && latest !== null && [7, 8].includes(latest[1]) && latest[34] === 1 && !latest[33] &&
        !latest[30] && !latest[31] && latest[39] === 1 && latest[40] === 1 && latest[41] === 1 &&
        retiredCore(latest) && retiredView(latest.slice(128));
    const passed = !sessionError && cleanupPassed && latest[1] === 7 && !latest[35] && !latest[36] && latest[37] === 1 &&
        stopAccepted && latest[17] === sequence && latest[11] === sequence && latest[12] === 3 && latest[13] === 1;
    emit({ event: 'frontend_runtime_finished', schema, generation, at_ms: lastAt, values: latest, samples,
        passed, cleanup_passed: cleanupPassed, stop_requested: stopRequested, stop_accepted: stopAccepted,
        error: sessionError, host_heartbeat_rejected: hostLost, clock_started: false,
        local_input: localInput, local_input_values: latestLocal, local_input_samples: localSamples,
        local_input_active_observed: localActiveObserved, local_input_cleanup_passed: localCleanupPassed,
        view_workload_observed: latest !== null && latest[24] > 0, network_active: false, gameplay_ready: false, full_mta_ready: false });
    if (!passed) throw new Error('MTA frontend runtime ended without a verified clean requested stop');
}

try {
    runAdapter();
} catch (error) {
    emit({ event: 'adapter_failed', phase, error: String(error), game_adapter_active: false });
} finally {
    // This covers controlled stop-key exit and script exceptions only. It is not a
    // guarantee that CLEO executes finally on forced reload or engine shutdown.
    if (controller && controller.running) controller.stop('script_exit');
}
