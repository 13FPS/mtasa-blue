# Definitive Edition adapter owned by MTA

`Game DE` is a normal project in `MTASA.sln` and produces `Bin/mta/game_de.dll`.
MTA Core owns its loading, initialization, pulse, reset, shutdown and release
through `CGameAdapterModule` and the versioned SDK `game/CGameAdapter.h`.
The module provides no separate transport or script-host lifecycle.

The shared `CGameDE` base implements timing, the native owner's `CClockDE`
and MTA's four-method `CKeyGenDE`. The client classes `CGameClientServicesDE`
and `CGameClientPresentationDE` implement every remaining virtual method.
The adapter still returns null from `GetGameInterface()`. A live game needs
qualified native providers for the session, its managers and the player.
The production timing owner does not yet supply those providers. Connecting
the x64 network module alone cannot enable gameplay.

Core can opt into engine work with `BeginNativeClientFrames`. It requires
the V2 loaded session export and a current presentation lease. V1 callers
continue to observe preparation or claim presentation without a frame sink.
Once the engine confirms publication, a producer pulse requests one client
callback. Repeated pulses coalesce. The callback receives the session's
`CGame` on the engine thread and can use it synchronously. A failed callback,
changed actor or changed stock model closes publication. Keep the callback
and its context alive through native clock retirement, even if Begin returns
a cleanup token on failure.

`CGameClientPresentationDE` asks the lifecycle owner to prepare the session's
26 typed manager entries, then binds its own world and animation manager.
Core's presentation lease is consumed only after those checks succeed.
The game retains the concrete manager owners because Core and Deathmatch
cache SDK pointers. A missing required service refuses the call. The nullable
renderer, handling, vehicle audio and FX manager queries can return null.
The environment provider must return an observed value for settings and
writes, including gravity. The timing reader's shared gravity coefficient
does not authorize a write.

`CGameCameraAudioDE` adds the camera, audio engine and sound manager getters to
the DE game. The session owner supplies the camera and audio engine and keeps
them alive through Deathmatch shutdown. Immediate world-sound cancellation
uses the same sound manager returned by `GetAESoundManager()`.

`CGameClientServicesDE` returns the camera's pool registry through `GetPools()`
and checks that the registry belongs to the game's native owner during
construction. It also returns the session's `CGameSettingsDE` through
`GetSettings()`. It reads the Core profile for shadow preferences and player
and vehicle FOV. Applying those preferences requires the owning backend's
shadow and FOV setters. A prepared game checks its generation before returning
any of these services. The SDK's nonthrowing pool getter returns null for an
expired generation. Cached player context also expires with its game.
The session can bind its animation manager once. Both binding and lookup
verify the game, animation and block owners and the current generation.
The player's named animation query rechecks the selected actor, manager,
pool and render clump around the lookup. The DE animation manager still
needs a native provider for named clump associations.

`GetWorld` returns the world bound to the prepared game. Ground height,
line of sight, current area, jetpack height and ignored-entity operations
use that game's native services and pool. Cached world pointers reject
queries after a save change. Deathmatch uses the height query to calculate
the player's distance from the ground. The world's collision-loaded query
and CJ's collision references use one store. The retail owner must provide
it through `NativeCollisionStoreAccess`.

`CWorldSessionDE` implements all 28 world methods. New operations require
separate services from that game's timing owner.

* `NativeWorldEntityAccess` resolves SDK wrappers and opaque interface keys
  in the owner's registry. Add and remove check the allocation, original
  membership and final linkage. A raw pointer or a building index alone
  cannot establish identity.
* `NativeWorldTraceAccess` supplies roof, line, mesh and sphere results.
  The SDK caller receives collision point ownership only after validation.
* `NativeWorldRailAccess` supplies the track snapshot for closest-node
  selection and evaluates positions along a track in the engine.
* `NativeWorldPropertiesAccess` applies area, movement limit and occlusion
  changes. Surface resets require stock rows from the same engine and
  preserve adhesion limits. Surface IDs run from 0 through 178.

These four services have controlled test owners. The shipping timing owner
does not supply them yet. The x64 game service test links the production
world objects, exercises all four routes, and runs Deathmatch's Lua surface
callbacks against a controlled table. This verifies the SDK contract without
starting a playable game.

`InitLocalPlayer` associates the Deathmatch entity with the player selected
by the current DE player-info service. The session can supply a typed factory
when the pool has no SDK player for that actor. Registration checks the actor
again after construction. A refused association withdraws the new registration.
The session owns the retained wrapper through retirement. Deathmatch retains
a cleanup handle to the accepting pool. It can release its own row and stored
client pointer after the native generation expires. Clearing or detaching the
row expires every copy of the handle. A delayed cleanup or spawn packet cannot
follow a new claim even when the same client takes back the same player.
Core key binds and mouse steering use the same local actor lookup.
`CGame::InitLocalPlayer` now takes the common `CClientEntity*` so the client
compiler performs the ped-to-entity conversion. Its virtual slot and pointer
layout are unchanged in the x86 and x64 builds. External source overrides
need the updated parameter type.

`GetModelInfo` checks the slot, owning game and validity of each borrowed model.
Passing Core to the prepared client game constructor installs the stock CJ
and skin 7 providers together. The first request reserves a reference for
that slot. If classification fails temporarily, a retry reuses the reservation.
Each wrapper verifies the current model type and player collision identity.
The Lua catalog can enumerate a stock skin before its wrapper exists.

The retail mission script reads the local character, skin, position, heading
and velocity, checks the character and skin again, and publishes one sample
for the active frontend generation. Core forwards it to its own game adapter.
The adapter copies those values into its existing local observation and the
versioned player sample API. A refresh publishes one replacement so the engine
cannot mistake an intermediate clear for a player withdrawal. A producer
withdrawal clears both reads. Without a fresh sample, the adapter expires the
observation after one second. The receipt identifies the generation and
sequence Core accepted. When GTA reloads
a save, the next mission script resumes that sequence in the same generation
after the previous publisher thread exits.

While the prepared session is waiting for client services or stock models,
or when running an observation-only session, Core can call
`ReadNativeLocalPlayerFrame` through the optional `ReadGameLocalPlayerFrameV1`
export. The engine callback verifies the same script publication, pool
allocation, native model and render association across the read. The frame
keeps the script skin separate from the native model and includes the actor's
position, velocity in SDK units, status and presence of a render link. A new
publication, an expired sample or a failed actor read invalidates the frame.

Check each optional result before using its values. The area is a full
32-bit value. The camera reports its position, a point one unit forward,
transition state and field of view. A separate result tells Core whether the
stable main camera target matches the selected player. A fixed camera can
have a valid view without that match. A successful stock check only confirms
distinct, stable bank entries for models 0 and 7. A missing entry can coexist
with a valid actor. These observations grant no model references, control
over the player or permission to publish a game.

The pool factory can construct `CPlayerPedCompositionDE` directly. It
implements the complete SDK player surface and the physics repair hook.
Spawn, motion, pose and interactions check the actor and version of its client
claim across callbacks. Losing and reacquiring the same client address
invalidates an in-progress operation. Entity selection supports registered
peds and clearing the target. An unknown target cannot be reported as empty.
The player can report stable contact even when the object lacks a registered
wrapper. The native reader checks the support pointer before and after the
lookup. Only a registered ped can be returned as an SDK entity. The standing
transition and movement state are independent of contact. Unfreezing keeps
friction disabled at the static mass threshold. The SDK checks the speed lock
after the friction change and confirms landing and turn speed after releasing
the stay-in-place flag. Before and after the task reset, the SDK checks the
selected manager and each occupied root in its task pool. The engine can
replace tasks during reset. Duplicate roots, recycled rows within one
observation and a different manager stop further movement changes.

Deathmatch copies an explicit spawn position before the first callback.
The DE wrapper checks raw placement, positive finite health, ped state and
the original task manager before removing goggles and again after confirming
their removal. It updates the physics recovery position only after both
checks pass. A refusal after an engine effect never retries that effect.

For a claimed DE player, the optional installed-skin query checks the live
ped model and clump together with the model bank and render source. Stock
models 0 and 7 must also have their own streamed-in row. A stable mismatch
allows the normal repair path. An unavailable or changing source interrupts
the attempt, including deferred model completion.

The local player reads and writes target rotation in radians independently of
current facing. The native owner can reset the turn rate to 7.5 without
changing either angle. A full initial state reset still requires the engine
task reset and landing transition. The status writer verifies the selected
actor, preserves the entity type in the same byte and checks the result.
Only owners without a status interface use the metadata reader. Vehicle lookup ignores the old
vehicle link while the player is on foot. A nonzero link for an occupied
vehicle must resolve twice to the same SDK wrapper and client through the
active pool. The retail pool still lacks a native vehicle registry.

Deathmatch stores the local ped's task manager during stream-in. The loaded
adapter therefore reports `MissingPlayerInteraction` if its issuer lacks
[`NativePlayerIntelligenceAccess`](NativePlayerIntelligenceAccess.h). When
the player has a registered reference, the factory requests the corresponding
intelligence and task manager together. It verifies the owner, reference,
selected row and manager identity before returning the player. A cancelled
or refused request withdraws the provisional row. Retirement releases the
intelligence before its manager and releases the ped reference last.

Observation alone can still use a player without that provider.
[`NativePlayerTaskServices`](NativePlayerIntelligenceAccess.h) supplies the
concrete manager when the owner provides registered task wrappers, active
task lookup, mutations and an intelligence factory. Its first binding pins
the manager allocation across stream-in. Native slot reads distinguish an
empty cell from an occupied task of unknown type. Pool occupancy alone
cannot establish the lifetime of a borrowed SDK task.

The retail owner still lacks that registry and the complete callbacks for
task reset, landing, skin replacement and resurrection. The controlled
host supplies these dependencies. Run `test_clock_service.ps1 -Scope
PlayerTaskOwner` for the native callback fixtures and
`test_local_player_composition_sdk.ps1` for SDK spawn and failure cases.
A successful claimed spawn also requires the linear velocity reset to read
back as zero on the original claim. An unconfirmed write fails spawn without
repeating the operation.

The timing owner reads movement and ped state for a registered local player
and can change ped state. The explicit static flag and the hold while waiting
for collision can be changed independently. Both operations refuse nested
placement and preserve the other flag and moving-list membership.

The moving-list and world membership operations check the registered ped,
pool allocation and sector links before and after the native call. The native
pointer overloads of `CWorld::Add` and `CWorld::Remove` also accept current
building and dummy allocations. After a registration miss the owner checks
the exact pool slot and all sector links, then verifies membership on that
same allocation. A refused registered operation is never retried by slot.
Other entity kinds still require their own native owners.
World removal checks IPL streaming and cover cleanup readiness before
disabling streaming. The game checks session ownership on both sides of
each IPL and cover operation, including the final restore.
The retail owner must implement `NativePlayerSpawnAccess`,
`NativePlayerMotionAccess`, `NativePlayerPoseAccess` and
`NativePlayerInteractionAccess` for the same retained player token.
Attachment and damage references carry their own registration identity.
Bone Euler angles use degrees. The SDK returns IK wrappers by owning pointer,
so `CPedIK` now has a virtual destructor. Rebuild consumers and providers
together when updating the SDK.

Run `pwsh -File Tests/definitive/test_local_player_composition_sdk.ps1 -GameDeDll <path-to-game_de.dll>`
to exercise on-demand registration, Deathmatch packet dispatch, movement,
rendering, IK ownership and interaction retirement with controlled native
services. The adapter sample comes from the supplied x64 module.
The player can retain its SDK weapon slots and ped sound service. Slot lookup
checks the selected actor, and voice reset restores the type and ID captured
from that actor when its sound service was bound.

Both stock player models implement the full model SDK. The game restores
flags, alpha and texture dictionaries on published models. Each saved default
belongs to one allocation. An alpha-only change preserves additive blending
and a failed transfer leaves earlier successful changes available for reset.
The retail model owner still needs to provide flag, texture dictionary,
numeric voice and forced-unload operations. The isolated SDK and service
tests supply controlled implementations of these operations.

The file-audio container follows the cooked PAK, bank and sound references to
the selected sample. It returns stored Vorbis audio for a SoundWave. For the
retail engine and horn cues, it renders the authored segments or gain curve to
a finite PCM16 sample using the calling session’s initialized BASS decoder.
The existing MTA sound call controls looping. Setup and verification commands
are in the [DE audio instructions](../definitive/README.md#sound-effects-and-radio).

`CCameraTransitionDE` reads one `CameraTransitionSample` for each state,
FOV or matrix query. A DE session camera must supply a `CameraTransitionSource`
that captures state, FOV, world position, look-at target and up direction from
the same camera update and reports unavailable samples explicitly. The enclosing
session must keep this source alive as long as the camera. The native timing
owner reads the transition, camera matrix and shake force during its engine
callback. Field of view, shake force and camera matrix changes share a
guarded writer. `SetMatrix` preserves padding, checks each vector in engine
order and confirms all twelve components. An uncertain partial update blocks
further writes. Positional shake and world-sound playback still require
native providers.

Deathmatch queries the optional `CCameraTransitionFOV` interface to read a DE
transition's activity and field of view from one update. An inactive transition
uses the active camera row. The original `CCamera` interface remains binary
compatible. Lua's `getCameraMatrix` uses the same zero-roll direction as
`setCameraMatrix` when looking straight up or down.

Run `pwsh -File Tests/definitive/test_camera_basics_sdk.ps1 -Architectures x64`
for DE transition dispatch and pose tests. Run
`python Tests/definitive/test_client_camera_fov.py --arch x86` and repeat with
`--arch x64` for the Classic calculation and Deathmatch camera selection.

To exercise the getters offline, build the Release x64 Game DE target and run
`python Tests/definitive/test_game_camera_audio_de.py "<Game DE object directory>"`
from the repository root. The host links production objects, requires a
concrete game and supplies controlled engine dependencies. Through the SDK
getters it checks a rolled DE camera transition, a refused camera sample,
world-sound cancellation, shadow resets and FOV application across two games
with different Core profiles. It also checks player lookup, cross-owner camera
rejection and session expiry. The public adapter continues to return a null
`CGame` pointer.

`SetAsyncLoadingFromScript`, `SuspendASyncLoading` and `IsASyncLoadingEnabled`
now use the same MTA-owned loading policy as the classic backend. DE uses a
monotonic elapsed-time clock for temporary suspension, so pausing native game
time cannot prevent automatic resumption. This implements scheduling policy;
it does not reuse classic streaming rows or invent native model operations.

The three SDK scalar setters share the clock owner's internal timing access:
`SetTimeScale`, `SetGameSpeed` and `SetMinuteDuration`. Originals are captured
on the qualified native callback, and failed writes or rollback retain that
owner. Timing restoration does not rewind the displayed clock or native timer.
The internal timing mode additionally implements SDK `Pause` on the same owner.
It attaches the native timer and clock continuations together; only two proved
gameplay origins admit client timing writes, after the original timer returns.
This callback remains available when pause skips clock/weather progression, so
an initially paused game can be unpaused and original pause state can be restored.
Clock readiness and clock commands still require the clock continuation. Failed
restoration or detachment retains both hooks and the handler's lifetime. The
exported V1 clock service remains clock-only; live pause behavior is untested.
This adds no wire protocol or full-game capability.
`GetFPS` reads the independently proved native averaged-FPS float using a
separate guarded reader method; existing timing values remain 64 bytes.

Nine existing `CGame` streaming-ID methods read the checked native category
operands: DFF 0, TXD 20000, COL 25000, IPL 25255, DAT 25511, IFP 25575,
RRR 25755 and SCM 26230. `GetCountOfAllFileIDs` includes all 26316 native rows,
including the four list sentinels, matching the SDK's array-count meaning.
The reader pins the classifier, filename selector, initializer and actual stride
before returning those operands. DE's 16-byte rows remain private; these getters
do not expose or cast them as classic 20-byte `CStreamingInfo` structures.

`CGameDE::GetSystemState` reads the native dispatcher and maps the four proved
states to the existing SDK enum: frontend initialization, frontend, gameplay
initialization and gameplay. Early native states 0–5 remain unproved and refuse
explicitly, as do changed bindings or an unknown state. The same profile and
codec serve `SetSystemState` through the existing timing owner's natural engine
callback. Generation, thread, expiry and native binding checks precede an exact
four-byte compare/exchange, so an intervening engine transition is preserved.
This persistent request is not rewound at cleanup. `StartGame` still needs its
separate managed-menu and native loading transaction; assigning state 8 alone
does not establish cold-start readiness.

`VerifySADataFileNames` checks the twelve names consumed by the native loaders,
including decoded operand relationships and embedded path chunks. A changed name
returns false; an unavailable or changed binding refuses explicitly. It neither
opens game files nor validates their contents. The internal reader checks two
fresh samples and keeps its owning thread; unrelated matching strings cannot
stand in for the loader operands.

MTA's existing per-game diagnostic reference, lazy ped context and three typed
handler registrations also live in `CGameDE`. A missing local context resolves
through the current player's pool row on each DE lookup. An explicit ped context
is retained until cleared. Both game backends share the jetpack weapon
permission policy. Its storage starts disabled, matching the classic factory's
`ZERO_ON_NEW` allocation and making that initialization explicit for both
backends while preserving the classic member's size and alignment.
Map/reset packets continue to select the allowed weapons.

The existing `IsCheatEnabled` and `SetCheatEnabled` SDK methods now cover MTA's
four settable world properties: `hovercars`, `aircars`, `extrabunny` and
`extrajump`. Native registrations, the direct-toggle dispatcher and physics
consumers establish each DE flag independently. Reads and single-byte atomic
writes borrow the timing owner's admitted engine callback; unknown names return
false and unavailable native access refuses explicitly. These persistent
settings persist across timing cleanup. `PerformChecks` compares all 19
registry entries with the game's accepted settings. Any unreadable entry
fails the check. `ResetCheats` requires a generation-bound reset followed
by a complete readback. The live owner still lacks full registry coverage.

Classic and DE also share the SDK's weapon-info slot selector: 47 standard
wrappers and three eleven-slot skill rows. DE's actual `GetWeaponInfo` override
requires a genuine wrapper provider; it never treats a native data row as a
`CWeaponInfo`. Invalid requests return null, while an unavailable accepted slot
refuses explicitly. The checked native reader now maps DE's actual eighty
112-byte rows using its initializer, loader stores and selector. Thirty-one
existing SDK getters read fresh qualified rows through `CWeaponInfoReadDE`.
This uses independently decoded fields rather than casting a classic weapon
structure. Mutators and the live pointer accessor remain separate work, so the
read slice remains abstract and no complete weapon provider is published yet.
`CWeaponInfoWriteDE` adds eighteen existing SDK setter methods through the same
qualified engine generation. Float, short and DWORD intents write only their
proved fields; flag updates preserve unrelated native bits. The animation group
is checked against the real native count, and every CAS/retry and readback
acceptance checks callback authority. Confirmed writes persist after End;
unconfirmed reads are explicit failures and never trigger a whole-row rewind.
Slot and fire-offset methods remain unfinished.

`CWeatherTransitionDE` supplies the existing SDK's `Get`, `Set`, `Release` and
clock-resync methods through that same native callback owner. DE uses WORD
weather types, a full `0xFFFF` release sentinel and an integer seconds-within-hour
wrap comparison. The native timecycle loader establishes 23 valid weather
columns. Paired updates journal only incomplete operations: recovery compares
the last owned value, preserves later engine edits, and retains the owner while
potentially owned data remains unresolved. Successful settings persist after
End. A superseded field retires with `OwnerConflict` and `restored=false` rather
than claiming that its original value was restored. Scalar overrides remain
pure, so this is still an incomplete weather provider.

Eight scalar getters additionally read Rain, WetRoads, Foggyness, Fog, RainFog,
WaterFog, Sandstorm and Rainbow from their actual native producers. They borrow
the same engine callback owner and preserve finite native values without a
guessed range clamp or cached fallback. Failed reads preserve the caller's
output. These observations do not suppress native writers or implement scalar
Set/Reset operations. WaterFog has a proved native producer; a separate DE
rendering consumer and visible effect remain unverified.

`IsAtMenu` separately observes the real SA interface's managed menu widget and
the legacy frontend screen count/pending slot. The concrete owner type, native
pause-menu creation/resume paths, page policies and ASLR-relative pointers are
checked before two matching snapshots can publish a result. Screen pointers
remain opaque; no native function is called. The separate intro-movie widget
does not contribute to the menu predicate. Unknown owners or failed reads
refuse explicitly. These snapshots grant read ownership, not an engine lock,
GC lifetime pin or lifecycle-write authority.

The separate application-frame observation reuses the retained native owner
without installing clock/timer hooks or admitting clock commands. Its handler
runs after the original function, only for the verified normal invocation;
the loading-loop origin remains excluded. Core consumes a separate 128-word
value report through the existing worker and cleanup path.

The October 19 gameplay trial passed with 277 observed frames in native state 9.
Both `Loading` and `SimpleFade` lookups found nonnull configured classes on all
277 frames, with no lookup failures or clock/input writes. Hooks and held-thread
debt retired, Core/XML/pthread unloaded, and normal shutdown was acknowledged.
This establishes opaque dictionary membership during gameplay, not class
inheritance, UObject lifetime, frontend-state-7 readiness or permission to call
`StartGame`. The evidence is retained under
`Build/definitive-recovery/current-actual-application-observation-checkpoint.json`.

The optional startup-prerequisite observer extends that transaction with a
separate 256-byte SDK record and 192-word Core report. The existing frame record
and worker retain their ownership and cleanup semantics. On the same qualified
post-original callback, it checks the configured UI classes against cached
`UITransitionScreen` metadata, finds the enclosing declared game-mode class and
correlates its interface back-reference, then conservatively observes its world
link. Missing caches, a wrong type and a refused read remain distinct results.
No native class initializer, getter, provider or `StartGame` method is called.
The observer has its own package flag and cannot combine with clock writes,
input or rendering.

The combined October 19 gameplay trial passed on runtime `a089e0c7b`: all 65
natural frames observed both compatible UI class relations, the correlated
game-mode owner and its conservative world link. No scope or per-probe reads
were refused. Core/XML/pthread retired, the expected backend/Bridge process
lifetime remained, all 14 log prefixes survived, and normal shutdown was
acknowledged. The user reported normal GTA continuation. Evidence is retained
under `Build/definitive-recovery/current-actual-startup-observation-checkpoint.json`.
These gameplay observations do not establish UObject lifetime, controller/UI
provider readiness, frontend-state-7 readiness or permission to call `StartGame`.

Controller/viewport provider reads now reuse that same native callback owner.
The world's first controller entry is an eight-byte weak record: its registry
index, serial and item flags must resolve before the declared controller class
can be checked. The viewport is checked against its declared class, and its
cached UI provider stays opaque. A missing cache never runs native allocation.
Two matching paths and guarded read bookends reject moving dependencies without
claiming GC lifetime. The internal `ReadStartupProviders` method also correlates
the enclosing owner/world before and after those reads. This path has no new
SDK export or separate diagnostic pipeline and is not yet live validated.

Only the exclusive read-only startup observer may now arm and poll before CJ
exists. Its previous player gate prevented frontend-state observation. Other
trial modes retain their player checks. This permits diagnosis wherever the
CLEO host is available. The October 20 native-main-menu attempt confirmed JS
entry and arming, but its post-chord log stayed byte-identical and Core never
started. Script resumption and key delivery remain separate unproved host
boundaries; no native frame test ran. All fourteen logs and normal shutdown
are saved in `Build/definitive-recovery/current-startup-observation-frontend-attempt.json`.
Frame yields and bounded chord-only activation receipts now avoid relying on
advancing game time in this exclusive observer. That change still needs a
live check; no native startup operation is enabled.

The separate optional local-input lease reuses MTA's retained `CKeyBinds` and
controller synthesis for six on-foot actions, with a 500 ms owner/generation
and focus limit. The combined menu/input milestone passed in GTA on October 19
using runtime `4ed8f898a` and capture tooling `2602e1375`: two views retired on
the same Core owner, local input renewed between them and retired before the
next view, and final Stop left native generation 4 retired with neutral input.
Core, GUI, XML and pthread were absent from the final live module snapshot;
the expected backend PIN and Bridge lifetime remain separate. The human report
was "All checks worked"; physical keys, Quit clicks and appearance are human
observations rather than machine proof. Raw logs, protocol results and separate
shutdown evidence are referenced by
`Build/definitive-recovery/current-actual-local-input-checkpoint.json`.
This result adds no advertised gameplay capability or full `CGame`, and full
client startup/networking remain incomplete under the **EXPERIMENTAL** notice.

The opt-in clock service implements the existing SDK `CClock` interface behind
an optional, separately versioned adapter contract. Core queues clock commands;
only the exact-image native continuation after clock progression adopts an
engine thread and calls that interface. No partial `CGame` is returned and no
gameplay capability is added. Ordinary module startup does not activate it.

`CClockDE::Set` preserves classic behavior: hours 0–23, minutes 0–60, and the
native last-minute-change timestamp. It does not call DE's script setter, which
normalizes values and changes seconds, calendar fields and another flag.
Freeze bypasses only the reviewed clock arithmetic; it leaves the surrounding
frame and weather continuation intact. The logical five-byte branch uses an
aligned atomic eight-byte change that preserves its three preceding bytes.
Thread quiescence, original bytes, page protection and instruction-cache
acknowledgements remain explicit cleanup obligations.

This bounded service expires without a fresh producer heartbeat. After a clock
mutation or an attempted mutation that leaves recovery debt, End restores captured
displayed time and fractional-minute phase against the current native timer.
A session that only reads retires using verified current values, preserving
natural time progression without writing captured clock values back. Neither
path rewinds the global timer or writes the engine's stored clock slot.
Failed restoration, detachment or peer-thread resumption retains ownership for
retry. `ResetTimeFrozen` itself retains the SDK meaning of unfreezing, separate
from restoration of an experiment's captured state.
Clock admission excludes native input and render service ownership across
adapter instances; input and rendering can still coexist for MTA's frontend.
Core reserves cleanup diagnostics before Begin and requires explicit End or
Reset after any attempted admission before starting another native service.
The separate `package.ps1 -Mode Smoke -MtaCoreClockReference` candidate uses
the existing Core startup worker and optional `CClock` provider for Read commands
only. It owns the base 23-file package, excludes input/render/GUI trials, and
creates no GUI or NPC. It applies no player input or game-time writes. After
qualified readiness it observes up to ten seconds of natural clock progression;
readiness has its own ten-second limit. Cleanup retains the worker and Core until
native retirement is independently proved.

The Windows native fixtures exercise the production Detours callback, patch,
memory and recovery paths. The deterministic Core lifecycle fixture checks
matching Read acknowledgements, timer progression, cancellation, deadlines and
retained cleanup with allocation tracking on x86 and x64. Optional-module and
classic compatibility remain separate checks. These fixtures do not execute
GTA's clock update.

The read-only trial passed in GTA on October 18 using runtime
`d9de393a1078deb12432bcdd984357eefb60b261`: **198 acknowledged Read commands**,
**608 qualified native callbacks**, **200 advancing-timer observations** and
**10,000 ms** of workload. The user reported normal GTA continuation. Native
hooks, pending commands, peer holds and recovery debt all retired; Core, GUI,
XML and pthread were absent from the final live module snapshot. The expected
backend module PIN remained separate from native service ownership.

Independent saved-evidence validation passed **5,033 protocol checks** and
**51 metadata/layout checks**. Normal exit preserved all fourteen captured log
prefixes and all 23 installed hashes; only CLEO appended its 74 shutdown bytes.
The runtime's thirteen source files were frozen before subsequent development,
and its raw logs, reviews and normal-exit proof are sealed in the workspace.
The pointer is `Build/definitive-recovery/current-actual-clock-read-checkpoint.json`.
This result covers Read only; the later bounded Set result below has its own
runtime and evidence. Full MTA readiness remains unverified.

The separate Smoke trial uses `-MtaCoreClockSetReference`,
with `MTA_CORE_CLOCK_SET_REFERENCE` disabled by default. It keeps the same 23
owned files and reuses Core's optional `CClock` provider for controlled Set/Read
commands and restoration on the native owner. Its separate mode18 / API1 /
128-field report preserves the completed Read trial's mode17 / 96-field
contract. Read and Set selections are mutually exclusive, as are input,
rendering and GUI trials. No GUI, NPC, networking or player-input write is
part of the Set candidate. Offline validation passed 710 native checks,
670 Set lifecycle checks per x86/x64 architecture, 125 worker cases and the
980-check Set package matrix. Native command completion now shares one
publication epoch with its observed clock values, preventing a new Set
acknowledgement from being paired with the previous observation.

On October 18, runtime `f749e634f1b8227123bb035a0868d4e614d620fa` passed the
actual bounded single-Set recipe. The initial producer Read was **19:11:53**;
**one Set to 12:15** was acknowledged after **62 ms**. **97 subsequent Reads /
98 total Read acknowledgements** observed progression through **12:19:43** over
**5,000 ms**, with **305 qualified callbacks** and **101 timer-progress
observations**. The user reported normal GTA continuation and a visible time
change. All **45 saved samples** passed **3,348 independent checks**.

Provider End verified restoration of its captured **19:11:48** and fractional
phase. The provider's capture is earlier than the producer's first Read;
restoration does not imply those observations are identical. Hooks, pending
commands, peer holds and recovery debt retired, and the final module snapshot
contained no Core/GUI/XML/pthread. Normal exit passed **159 checks**, retaining
all fourteen live log prefixes and 23 installed hashes, with only CLEO's
74-byte shutdown suffix added. The human normal-exit report and shutdown/Exit
markers are separate from the unknown OS exit code. Evidence is recorded at
`Build/definitive-recovery/current-actual-clock-set-checkpoint.json`.

This result does not exercise live Freeze, Unfreeze or ResetTimeFrozen and does
not enable full gameplay or networking. The completed Read milestone remains
associated with its earlier runtime. The port remains EXPERIMENTAL.

Optional native rendering diagnostics use the separate API1
`game/CGameRenderObservation.h` factory. It supplies an owner-thread checked
lease over `NativeRenderObservation`; allocating it performs no binding or
detour. Core explicitly begins the observation and copies only scalar state.
Failed Begin, End or final readback retains the lease and module. The consumer
caches actual ended values before Release, and Stop/Reset end this lease
before touching the game adapter. These exports leave ABI6 and every gameplay
capability unchanged.

The D3D11 candidate verifies the exact executable and complete 421-byte native
viewport function at RVA `0x1F5A430`. Callback-local vtable/RHI bindings and
member reads copy dimensions, presence flags and native return/counters.
No COM call occurs, no native pointer leaves the callback, and no input state
is changed. Entry and a normal native return do not prove that COM Present ran.
The D3D11 route is historical: the live game uses the separately pinned
D3D12 viewport callback. API3 adds callback-local COM metadata queries;
API4 also verifies the complete code signatures of the native custom
presenter without calling its methods. Older factory contracts are preserved.
The ten-second API4 trial now passes native callback observation, metadata,
presenter recognition, cleanup and normal exit through actual Core. Its 87
logged snapshots all identify the known presenter, while GPU ownership
remains unsupported: 603 rejected probes and zero accepted. No GPU commands
are issued, and recognition alone cannot authorize drawing.
API5 adds a separate D3D12-only lease over the natural standard Present entry,
scoped by the pinned native caller and exact system DXGI endpoint. It observes
backbuffer/queue association and CPU tracker values, and invalidates samples
on resize or destruction overlap. These checks preserve the earlier factories
and cannot establish GPU resource state or permission to draw. The normal
module and offline fixtures pass. The actual-game trial passed cleanup and
normal exit but refused the standard endpoint in all 87 logged samples.
A separate `ReadGameRenderEndpointDiagnosticV1` export now supplies 20 scalar
preparation/slot diagnostics only for an exact retained API5 lease on its
owner thread. Rejected reads preserve output; successful End preserves the
cache until Release. Core logs the values under its explicit DE root without
changing API5, ABI6, admission or the drawing gate.
See the [trial contract](../definitive/README.md) and
[current reuse boundary](../definitive/MTA_REUSE_PLAN.md).

The current factory contract is **ABI6**. Actual Core configured input can now
use the existing local on-foot movement writer after build-pinned eligibility
checks. `GetNativeMovementEligibility` requires the adapter's existing exact
image binding and preserves caller output on unavailable identity/readback.
Admission requires the verified local player/provider/pad0 identity, native
InVehicle flag clear, `PED_IDLE` and controls-disable word zero. Known mask and
positive flags must both be `0xF`. Only forwards, backwards, left, right, sprint
and walk are admitted. Weapon/task context and health-based death detection
remain unknown or excluded; this is not a general gameplay-context API.

Every prewrite native callback uses the complete live guard. During an active
trial, Core consumes eligibility published by that callback, tied to its
generation and local identity, and no more than 250 ms old. The pre-install guard
seeds the publication; callback observations refresh it. This avoids treating engine globals borrowed
for other characters as the active local callback's context. Stale, inactive or
other-generation publications cannot authorize a new Core frame. Before Begin,
Core may wait within its existing readiness budget without applying input.
The writer sends MTA's shared synthesized current/previous controller state
through the verified DE player-control callback. Real repository Detours scopes
the pad replacement and action-provider membership, availability and value
queries to that callback. Ordinary unowned callers retain the original engine path.
The saved 96 pad bytes are restored before returning or propagating an original
exception. Physical input-source tables and their event queues are never written.
The trial is limited to 35 seconds with a two-second input freshness limit;
it disarms on changed identity/context and retains its module if cleanup fails.
Its separate `NativeMovementWriteCandidate` capability does not enable the
full `EngineInputWrite`, remote-player or `CGame` gameplay requirements.

`package.ps1 -Mode Smoke -MtaCoreMovementReference` stages the separate
23-file configured-write trial. **Bounded local forward movement is now live-verified.** Actual
Core owns the XML module, saved MTA bindings, `CKeyBinds`, pulse and synthesis;
the bridge only schedules its worker and copies value-only snapshots for logs.
After manual F9 activation/release and a focused neutral key baseline, Core
starts a 30-second write window. Ctrl+Shift+End requests cleanup. The source
flag defaults false, ordinary mode changes clear it, and it cannot be combined
with other Smoke trials.

Pending End keeps the actual Core and worker alive until the scoped pad and
hooks are safely released. Cleanup deadline reporting does not abandon their
ownership. Two neutral action publications clear current and previous state,
then bind/XML owners are destroyed before terminal publication and adapter
teardown. A successful native module PIN persists for the game process;
snapshot field 94 records that actual PIN even after a later Begin failure.
Core unloads, but the backend may remain loaded with no live hooks or adapter.
Worker cleanup compares backend presence with reported PIN instead of requiring
DLL absence. Assess the 96-field log with
`python utils/definitive_edition/core_movement_log.py --log <saved-log> --output <assessment> --require-exit`.
Coverage requires forward, isolated forward walk, isolated forward sprint and
neutral, together with scoped-application/restoration and cleanup proof.
Focused offline checks pass 1,259 production callback checks and 1,520 module
checks. Normal Core/Game DE builds and 114 real Core entry checks in each
classic/DE layout pass. Full MTA startup, CGame, rendering, resources and
networking remain gated.

The corrected actual Core session completed in **30,009 ms**: **595 native
samples and 259 script snapshots** captured forward input, isolated forward
walk, isolated forward sprint and neutral. Its **1,801 scoped applications all
restored**, with **61,299 routed queries** and zero native failures. The human
reported normal walking and actual sprinting. Canonical current/previous ended
neutral; Core/XML unloaded; Game DE remained pinned as expected; all 23 hashes
matched. Normal GTA exit passed with the complete 99,637-byte shutdown log.
This proof covers the bounded local forward movement path through
actual MTA configuration, rather than all controller actions or full gameplay.

Core owns the existing five-module loading sequence in `CreateStartupModules`;
both classic render startup paths delegate with the same order and
flag-before-creation behavior. DE calls reject incomplete startup before that
flag or any classic module load. Core's DE `CreateGame` borrows an advertised
facade from its selected adapter on the owning thread; explicit ownership
prevents classic Terminate/delete or legacy-module unload of that facade.
The production backend still supplies no CGame, and full startup remains gated.

The first live configured-write attempt stopped after **1,049 ms** on an
unavailable producer eligibility observation. Its 20 native samples and 10
script snapshots show 63 applied/restored scopes with zero native failures.
Right Shift reached MTA's walk action, but forward walk/sprint were not captured.
Normal exit, Core/XML cleanup, expected backend PIN and all 23 hashes passed.
The human reported normal movement after a trial too short to establish the
combined path. The successful callback-publication retest is qualified above.

The preceding **read-only actual Core** session completed in **60,003 ms**:
**1,188 native samples and 515 script snapshots** show four directions, sprint
and neutral. Walk was not observed; the human was unsure which Shift was used,
so it remains untested. The strict reader reports `movement_coverage_missing`
with a clean lifecycle. Current/previous ended neutral, Core/Game DE/XML
unloaded, all 23 installed hashes matched and normal GTA exit passed. That
session assumed on-foot context and performed no engine writes; it does not
validate the new ABI6 combined write candidate.

**Historical ABI5 fixed-phase writer evidence.**
`package.ps1 -Mode Smoke -MtaNativeMovementTrial` stages the real normal-build
`game_de.dll` beside the diagnostic bridge. The bridge uses Core's actual
`CGameAdapterModule` consumer; JavaScript schedules logical MTA actions and
observes position/velocity. It does not force positions or animations. Arming
waits indefinitely for Ctrl+Shift+F9, then waits for all three keys to release.
The 22-second sequence is neutral, walk, pause, forwards, pause, sprint, neutral.
Ctrl+Shift+End cancels. The human evaluates actual movement in the game; the log
checks callback/query activity and restoration independently of visual quality.
Ordinary packaging and mode switches leave this write experiment disabled.

The first live write trial activated correctly but applied no input: its 117
hooked player-control callbacks ran outside the script's assumed thread, so the
guard rejected every scope and stopped at 2,036 ms. No local-CJ ownership is
inferred from that old foreign-thread counter. Cleanup and normal shutdown
passed. Its raw log and all 19 installed bytes are preserved with the trial.

The correction separates the Core/script producer from the verified engine
callback consumer. A short mailbox publishes complete MTA frames; the adopted
local-player callback consumes native previous state once per simulation step.
Callbacks never wait for the producer's mutex. Detachment disarms first, waits
through script ticks for in-flight hooks, then rechecks after thread suspension.
An unexpected overlapping control call that could observe temporary global pad
bytes aborts the experiment; ordinary passthrough calls remain unchanged.
Cleanup logs include the request time, retry count and exact bounded wait.

The corrected human trial passed all seven phases, including reported sprinting.
It recorded **165 samples in 22,031 ms**, with **1,317 scoped callbacks and
1,317 restores**, **44,655 routed queries**, and zero restoration, thread,
nesting or binding failures. End removed the hooks on its first attempt.
The complete saved log passes `--require-exit`, and all 19 installed hashes
still match after normal shutdown. Its 152,269-byte final log has SHA-256
`5f8f97e3c0e591bc953a12c54d1b491c6cc674a6322a5fa9d1fc66c4dce37dda`.
This validates the bounded local movement path. It does not establish every
controller action, remote contexts, configured-bind startup or the full client.
The saved phase comparison keeps velocity units and native move-state enum
meanings unqualified; the exact human report is preserved separately.

The following startup candidate now loads the actual opt-in x64 MTA Core and
lets that Core own this module. `-MtaCoreStartupReference` is a separate,
read-only Smoke mode with manual F9 activation. Core records its exact-image
binding and pulse before rejecting the still-incomplete gameplay contract;
the bridge copies those diagnostics before unloading Core. Its 21-file package
includes Core and pthread together. Core's real entry fixture passes 93 checks
without loading D3D9/D3DX9, and classic Win32 option/default compilation passes.
In-game Core startup now passes through its retained gameplay gate; full input/game/remote capabilities stay
disabled. The earlier movement result remains a validated local slice.

The first real Core load failed before this adapter was initialized. Its global
timing logger assumed a classic folder layout and touched missing localization;
the saved null-read dump matches an ordinary-host reproduction. Core's timing
path is now lazy and its x64 directory setter supplies the existing root
override. The actual Core fixture now checks both classic and DE adapter
layouts. The diagnostic bridge owns the whole Core lifecycle on one worker and
the script yields between polls; cleanup and diagnostics remain on that worker.
The corrected live startup probe completed in 70 ms with phase6/capabilities97,
the expected InitializeCore result5, no Win32 load error and clean module
release. The human reported GTA continued normally. All 21 owned hashes match,
and a separate module snapshot confirms Core and Game DE unloaded. Normal exit
and all 21 installed hashes pass. This does not start full MTA gameplay or rendering.

Actual Core configured controls now have a context-fed `CKeyBinds` frame path.
Classic input calls its shared frame builder and wheel finish; an actual-class
fixture feeds those configured action/context frames through the real Core
consumer into this unchanged module. It passes 185 binding/adapter checks plus
33 host checks, including aliases, remapping, callbacks, context mutation,
wheel publication and canonical current/previous state. The test DLL reuses
normal Core objects and adds test-only exports; normal client exports are
unchanged. The subsequent Core-owned 60-second reference loads actual MTA XML
records and polls configured keyboard routes through the same bind manager,
publishing movement actions into this unchanged adapter. It ends with neutral
current/previous frames and releases its XML/bind owners before Core teardown.
The on-foot context is explicitly assumed, and the reference performs no
engine writes. The extended actual XML/bind-manager/adapter fixture passes
318 checks plus 34 host checks. Its completed live result is qualified above:
Walk was untested, and engine context remained assumed. DE GTA-default imports
remain incomplete. The earlier fixed-phase writer proof is preserved separately
from the new Core-owned configured-write candidate.

The earlier ABI5 offline checkpoint passed 351 production callback cases, 7,413 routing
cases per architecture, 1,512 module cases and 76 x64 Core-consumer cases.
Normal Release/x64 Core/Game DE builds, the real Core entry fixture (26 checks)
and classic Win32 compiles with the option enabled/disabled pass. The package
passes 160 ownership/mode checks, including replacement of the 19-file candidate.
Script and saved-log tests include logs emitted
by the actual controller simulation; these are explicitly not live movement
evidence. Assess the human trial with
`utils/definitive_edition/native_movement_log.py --log <saved-log> --output <assessment>`;
add `--require-exit` after normal game shutdown. The current installed trial
and preserved prior log are linked from
`Build/definitive-manual-test/current-native-movement-test.json`.

The module supports **observation ingestion**: it validates and stores
caller-provided position, raw velocity and explicitly covered controller state.
The controller snapshot implementation lives here; the earlier probe includes it
through a compatibility header. Storage acceptance does not establish an engine binding.

**MTA input synthesis** reuses the digital action policy extracted from
`CKeyBinds::DoPostFramePulse` into `Shared/sdk/CControlStateSynthesis.h`.
The classic caller and this module use the same implementation. The existing
44 action identifiers retain their values in `Shared/sdk/CControllerActions.h`.
`SubmitControlActions` accepts MTA's configured action state and player context;
`GetMtaInputState` returns current/previous canonical controller state, including
MTA's logical walk and radio fields. Sparse enum holes are rejected atomically.
Reset and shutdown clear both frames and the opposing-direction history.

This is logical MTA input, separate from native controller observations and
their coverage mask. It does not poll hardcoded keys, infer sprint from velocity,
apply joystick overrides, or itself write an engine pad. Core retains key bindings,
context-transition callbacks, focus/cursor policy and joystick merging. The
action interface was introduced in ABI2. Native binding/read methods arrived in
ABI3, raw device-source readback in ABI4, and the bounded write trial in ABI5.
ABI6 adds the eligibility method and actual PIN diagnostic used by Core's
configured movement trial. ABI1 through ABI5 are rejected before returning an incompatible
vtable. The historical probe's bridge
ABI is independent.

`BindNativeInput` explicitly binds the read-only `NativePadReader`. It reuses
[Plugin-SDK's SA Unreal pad signature and layout](https://github.com/DK22Pac/plugin-sdk/blob/15f15b60bbf74c106e1b496ff92c98764abf4605/plugin_sa_unreal/game_sa_unreal/CPad.cpp).
The exact local executable was scanned offline: the signature occurs once in
executable code and resolves to the proposed two-pad candidate at RVA `0x53e8810`.
The reader checks the known executable SHA-256, AMD64/PE32+ image bounds, live
instruction bytes and relative target, section attributes and readable committed
pages owned by the main image. It copies the proposed NewState/OldState offsets on the binding
thread and preserves caller output on failed reads. It installs no hooks.

Only a successful explicit binding adds `NativePadCandidateRead`; failed reads, reset
and shutdown discard that binding. Raw native state is separate from synthesized
MTA actions and caller observations. Keyboard aggregation, update timing and
actual controller semantics remain unverified. The test host rejects binding because
its executable is not the pinned game. A read-only reference now compiles this
same reader into the existing diagnostic bridge for a human-run game trial.
That trial exercises backend code; it does not construct a full MTA Core.

The native-reader source/build milestone passes 1,474 module checks, 59 x64
consumer checks, three x86 rejections and 1,325 reader checks per architecture.
The normal module and host builds and both classic Core compile-only
configurations pass. All 84 certified source hashes remain unchanged.
Certificate:
`Build/mta-owned-adapter-check/20261013-123815-061c097f099547aabb949f9e5694cf5a/test-result.json`.
The module SHA-256 is
`063cd5bc16c0900b498747aba226674f72bca6049145e18cd72b8225354abf7f`;
its imports are `bcrypt.dll` and `KERNEL32.dll`. Live native input remains unverified.

The live reference is selected with `package.ps1 -Mode Smoke -MtaNativePadReference`.
It captures both pads and their 24-field NewState/OldState pairs once per sample.
The proposed previous state comes from the SDK's OldState offset, independent of the previous
125 ms probe sample. The existing CLEO script only schedules this read-only
test and supplies position/velocity observations. It creates no NPCs or network
session and sends no input writes. Ctrl+Shift+F9 starts its 30-second budget;
Ctrl+Shift+End cancels. The human remains responsible for walking and sprinting.

The completed trial is recorded under
`Build/definitive-manual-test/current-native-pad-reference-test.json`.
Its bridge SHA-256 is
`a35be5c2ccb0ed34060874df04c4353c13bda32ff44cdda5d862fe669132e7f4`.
Build/protocol, recorder, log-reader, real bridge ABI, transport and installer
compatibility checks pass. A disposable 16-to-17-file upgrade also rejects an
occupied new script path without changing user bytes, then upgrades and verifies
the complete new install.

The first live trial completed **225 captures in 30,057 ms**, with cleanup and
all 17 installed hashes intact. The human reported normal walking and sprinting.
However, both proposed pads' axes, sprint field and complete OldState arrays
stayed zero. Pad 0's last byte pairs decode to constant floats 960/540; pad 1's
changing pair forms a monotone 32-bit value, not plausible button values.
The capture is preserved; this controller layout is rejected for input use.
`EngineInputRead` is **not advertised** by this reader. Its binding exposes only
raw candidate data for diagnosis, never engine writes or gameplay readiness.

Bounded disassembly shows the static address can be replaced by a pointer at
RVA `0x5067940`, followed by queries to separate action providers. That explains
why the signature alone cannot identify usable controller state. The live
alternate pointer and provider contract are not yet validated. The trial's
result and exact raw-log fingerprint are linked by
`Build/definitive-manual-test/current-native-pad-reference-test.json`.

The capability correction passes the normal module/host builds, 1,474 module
checks, 59 x64 host checks and three x86 rejections. Reader, snapshot and shared
MTA synthesis checks pass on both architectures; opt-in/default classic Core
compile-only checks pass. All 89 certified source hashes remain stable.
Certificate:
`Build/mta-owned-adapter-check/20261013-131359-179b301cb5fd43b4a095241b1fe834d4/test-result.json`.
The corrected module SHA-256 is
`0f9f42bb6ce3536f019528278ed96ac6f0b9394f09228fae91790cef6c086d85`.

ABI4 adds `ReadNativeDeviceState` through the same owning Core consumer. It
captures 127 raw signed 32-bit source values from RVA `0x5709A40`. This table
comes from the observed provider's native axis implementation, rather than the
rejected SDK controller layout. Exact live image-base/load instructions, PE
sections and committed main-image pages are checked before the complete copy.
Failures preserve caller output and discard the binding. A successful read adds
only `NativeDeviceStateCandidateRead`; physical key/action mapping, held/previous
semantics and `EngineInputRead` remain unavailable.

The same backend code is compiled into the diagnostic bridge. One capture
publishes pad and device caches together, and the additive `DE_NativeDeviceRead`
export retains bridge ABI2. The existing 30-second recorder now emits capture
version 2 with all 127 sources. Use `native_pad_log.py --require-complete
--require-device-states` when assessing this trial: an older pad-only capture
cannot satisfy that requirement. No game method is invoked by the new reader.

The ABI4 checkpoint passes 1,484 module checks, 64 x64 host checks/three x86
rejections and 1,331 reader checks per architecture. Normal module/host builds,
shared input regression and opt-in/default classic Core compilation pass.
All 91 source hashes remain stable. Certificate:
`Build/mta-owned-adapter-check/20261013-134635-a3a9288303824beb8307a81bee4f038e/test-result.json`.
The installed source-table trial is linked from the current native-pad reference
pointer; its physical mapping remains pending the human test.

The first source-table trial completed 225 captures and normal shutdown. Native
key-name initialization corroborates W=29, S=43 and A=42 in their recorded spans.
The native state writer distinguishes press/held (2/3) from release/rest (0/1).
D and sprint were beyond the 30-second window. The next recorder waits for all
activation keys to release, then allows 60 seconds. Arming before F9 has no
deadline. This low-rate diagnostic still does not establish a complete controller
or lossless input-event source; the adapter capabilities remain diagnostic only.

The release-started minute trial completed 449 captures with zero issues and
normal shutdown. It records D alone, W+LeftShift and 76 captures with W/D/LeftShift
held together. The human reported normal movement and uncertainty in the combined
segment; that segment's movement outcome remains unverified. Source 44's native
key initializer independently identifies it as D. Activation release preceded
DLL access, and all 127 sources were released in the first capture.

The next reuse slice extracts Core's existing bind-state decision into
`Shared/sdk/CControlBindState.h`. Classic `CallGTAControlBind` uses that helper
while retaining its original callback loop. This prepares the configured-input
bridge; it does not yet load MTA's bindings or write input in DE.

The extracted policy passes 12,650 frozen-original comparisons per architecture;
the callback loop remains token-identical. Classic Release/Win32 Core compiles
with the adapter option on/off. Formatting and source-hash stability pass.
Certificates: `Build/definitive-control-bind-state/20261013-145232-4e1b86db67ca420ba8ba8f3269c54d17/test-result.json`
and `Build/mta-core-control-bind-check/20261013-145446-ae11adf5769745c387d3ba95b8fba81a/test-result.json`.

The factory returns no full `CGame`. Engine input writes and remote player
context are unavailable. `--with-definitive-adapter` enables Core's early startup
check, which rejects these missing capabilities before the CCore constructor's
classic configuration, GUI, hooks and game factories. Full Core/multiplayer/
render startup remains gated even if a future adapter supplies those features.
The default classic startup is unchanged. In an opt-in x64 Core, the entry
point now recognizes the `SanAndreas.exe` basename before classic process
detection and skips classic DLL file-hook installation for that candidate.
This classification performs no file hashing or module loading under loader
lock. The constructor explicitly calls `BindNativeInput` outside `DllMain`,
where the backend verifies the exact executable and live instructions before
any engine access. A matching filename alone cannot enable gameplay.

The three existing Core stack walkers now initialize native PC/SP/FP registers
and select AMD64 on x64. Their no-symbol fallback uses the process's runtime
unwind metadata. The existing x86 crash-report/register SDK stays unchanged.
Focused checks pass 47 x86 / 48 x64 stack cases and 14 host-entry cases on each
architecture. The real classic Core translation units compile in Release/Win32
with the adapter option enabled and disabled; full x64 Core remains unported.
Certificates:
`Build/mta-core-stack-trace/20261013-151215-5409d36d1de64394a34b22bda3a87d0c/test-result.json`,
`Build/mta-core-definitive-entry/20261013-151228-a8b10ae865f04dce985b92cf2263fe51/test-result.json`
and `Build/mta-core-startup-check/20261013-153512-c674dfff31844486af06d93fa743a344/test-result.json`.

The subsequent real opt-in x64 compile passes all **99 Core C++ translation
units**, using an isolated generated project with its exclusion cleared for
diagnosis. This removes concrete classic animation layouts from the shared
multiplayer SDK, uses pointer-sized window procedures and widens stored CVars
for `size_t` consumers. Classic animation consumers include their concrete
backend headers explicitly. Native crash text retains full addresses; the old
DWORD register/registry schema and classic pool diagnostics are explicitly
unavailable on x64. The original native minidump is retained. This initial
diagnostic compile did not establish linkage or DE startup/rendering.
Source-bound compile evidence:
`Build/mta-x64-core-diagnostic/20261013-151313-6a609396/final-02/test-result.json`.
Native crash-text checks pass 7 x86 / 8 x64 cases:
`Build/mta-core-native-context/20261013-154019-93fc8f54e0a94d00b87863c5703bc908/test-result.json`.

The normal opt-in **Release/x64 Core now builds and links** all its real vendor
dependencies. Generate with `utils/premake5.exe --with-definitive-adapter vs2026`,
then build `Build/Client Core.vcxproj` in Release/x64. Configure `DXSDK_DIR` with
the D3DX headers and matching x64 import libraries. The output is
`Bin/mta/x64/core.dll`, with the real `game_de.dll` and `pthread.dll` staged
adjacent. Default classic project generation remains unchanged. Other Core
architectures/configurations retain their exclusions. The resource uses the
Windows SDK rather than requiring optional MFC headers, and libpng outputs
are separated by architecture/configuration for this opt-in build.
Certificate:
`Build/mta-x64-core-diagnostic/20261013-151313-6a609396/normal-build/normal-build-certificate.json`.

When building individual `.vcxproj` files, build `Build/Game DE.vcxproj` in
Release/x64 **before** Core so Core's post-build staging copies the current
adapter ABI. The normal solution carries this build-order dependency; invoking
Core's project alone does not build solution-only dependencies. Verify that
`Bin/mta/game_de.dll` and `Bin/mta/x64/game_de.dll` have the same hash before
testing the staged bundle.

`Tests/definitive/test_mta_core_entry.ps1` loads those actual DLLs in a separate
non-game fixture named `SanAndreas.exe`. It passes 26 checks: directory checks
return 3/4, exact image rejection returns 5 twice, the backend unloads after
both failed constructions, classic gameplay modules remain unloaded, and
Core unload returns normally. The log verifies rejection by the engine-build
gate rather than a missing DLL. Native memory access is rejected before it
starts. This executes the real Core entry; it does not launch GTA or establish
full DE startup/rendering. The Core DLL SHA-256 is
`80d7b32b3da3a73fe8c627f66d99ed4a9d3bf5a2de4e6696b5dee7607cbb5ca8`.
Certificate:
`Build/mta-core-entry/20261013-160014-38ecc56c59884f87b0c5a90cf3a68e68/test-result.json`.

The next engine trace finds that the pinned executable updates pads `0x188`
bytes apart, copies current/previous 48-byte blocks at `+0x38` / `+0x68`, and
stores the game timer at `+0x164`. This explains the old candidate's apparent
changing buttons: that old second-pad offset read the first pad's timer.
The raw keyboard states and pending edge queues are process-global. Neither
the mouse-oriented `BaseUpdatePad` hook nor a saved keyboard-table copy proves
a remote-player input scope. Field interpretation and the simulation boundary
must be established before enabling engine writes or advertising readiness.

The diagnostic reader now uses that corrected stride and block offsets, with
eight exact live caller/updater/getter instruction guards. A poisoned-prefix
regression fails with the rejected old layout. The corrected reader passes
1,527 checks on each architecture; the normal module passes 1,484 checks and
the real x64 Core consumer passes 64. Its DLL SHA-256 is
`ba0e134fdb7c33b2fde4ac491c44acb69bb2abcd5b986193a8249192a1afecc7`.
Backend certificate:
`Build/mta-owned-adapter-check/20261013-152908-dcdb17980528448ba321f8600eb72fac/test-result.json`.
The later crash-handling review fixes are covered by the newer Core compile
certificate above; the backend sources and module stayed unchanged.

The corrected-layout human trial completes 440 captures in 60,049 ms with no
issues, clean disposal and normal shutdown. The human reports normal movement.
W/S/A/D and W+LeftShift sources are active while raw velocity changes, but all
corrected current/previous pad fields stay zero. This supports the observed
provider-query path; copying the pad blocks does not establish keyboard input
materialization. No input writes ran. The raw log SHA-256 is
`f0200560bfc824657ef9199027be973aeee2db5f59f5b482b9640fdf50c11502`;
the trial is linked from `Build/definitive-manual-test/current-native-pad-reference-test.json`.

A bounded native trace identifies a player-control class candidate whose
vtable is at RVA `0x4319730`, slot `+0x50` targeting `0x124EAF0`. Its constructor
selects indexed player information and its control callback saves/restores the
active input provider. A bounded passive read during the human trial also
confirms the live local player's vtable, callback slot, player-information
pointer and pad selector against these exact-build values. Remote ownership,
callback thread/ordering and engine writes remain unverified. Scalar input methods can bypass
the pad block through action providers, so an override must also route those
queries inside the same owned simulation scope. The 127 physical sources and
pending edge queues must remain independent of remote input.

The on-foot trace further maps provider actions `0x1E` / `0x1F` to horizontal /
vertical movement and action `2` to sprint. The movement object scales provider
floats by 128. Native modifier action `0x6D` applies a 0.25 walk scale; the
canonical `m_bPedWalk` is also read directly by the on-foot task. The intended
write port must route membership (`0xC09750`), gated availability (`0xC097D0`)
and state (`0xC09990`) inside the owned player-control scope (`0x124EAF0`).
Returning unavailable alone permits widget queries to fall through to physical
mouse/touch input. These mappings are exact-build static evidence, not installed
hooks or a runtime write claim. Full control coverage, callback ordering and
restoration still need implementation and live validation.

Generate normally with `utils/premake5.exe vs2026`, then build `Game DE` and
`Game DE Host Tests` in **Release/x64**. Run the host executable with the absolute
path to `Bin/mta/game_de.dll`. It loads the actual module through the same Core
consumer, using an opaque owner fixture; it does not construct full Core or GTA.

The preceding observation-only milestone passed 1,079 module checks, 45 x64 consumer checks, three x86 rejection
checks, and 930 controller checks per architecture. The classic Release/Win32
Core translation units compile with the option both enabled and disabled.
Core has not been linked or launched by these integration checks.
Its certificate is preserved under
`Build/mta-owned-adapter-check/20261013-113152-f54e411c11b540eb9e6ec7f8b57577cc/`.
The current build and input checks are recorded by
`Build/mta-owned-adapter-check/current-candidate.json`.

`Tests/definitive/test_mta_control_state_synthesis.ps1` compares all controller
fields and six direction-history flags with the original committed keybind
implementation on x86 and x64. The real-DLL host also exercises action
submission, walk/sprint history, reset, foreign-thread rejection and unload.

The October 13 input milestone passes **298,447 differential frames** on each
architecture, comparing all controller/history values. Normal `Game DE`,
`Game DE Host Tests` and `MTA Control Synthesis Tests` builds pass. The module
passes 1,412 checks, its Core consumer passes 54 x64 checks and three x86
rejections, and controller snapshots pass 930 checks per architecture. The
Release/Win32 Core compile-only targets pass with the option enabled/disabled.
All 80 certified source hashes remain unchanged across these checks.
Certificate:
`Build/mta-owned-adapter-check/20261013-121621-e64f282ab4ee4f2ba5158847fc82482f/test-result.json`.
The actual module SHA-256 is
`1df11645e19a3562368a1bca3f30b89653e7e22c2662ec4d070cd62a77b7a02e`;
that input-milestone DLL imports only `KERNEL32.dll`. It has not been loaded into GTA.

For the classic Core compile, this workspace used Microsoft's signed
[D3DX package](https://www.nuget.org/packages/Microsoft.DXSDK.D3DX/9.29.952.8)
headers/import libraries in ignored Build, the repository's pinned
`install_discord` action, and its language-header generator. No downloaded
runtime DLL was extracted or executed. Build dependency hashes and signature
verification are preserved with the certificate.

The actual DE reference trial recorded changing raw velocity while all 20 pad
fields remained zero during keyboard/mouse movement. It does not verify input
mapping. Further work belongs in MTA's backend/startup/input services. See the
[port plan](../definitive/MTA_REUSE_PLAN.md) for the remaining engine boundaries.

Commit messages should explain the adapter-in-MTA goal, lifecycle and capability
decisions, and the build/offline checks separately from unverified gameplay.
