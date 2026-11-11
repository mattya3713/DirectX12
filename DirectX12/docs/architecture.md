# Architecture

> This file is a short orientation map for AI agents (Claude Code / Codex).
> It intentionally does **not** duplicate the project's real, continuously-updated
> design record: **`DESIGN.md`** (repo root) is the authoritative, living architecture
> and decision log — every non-trivial implementation phase this project has gone
> through is documented there with rationale, and it is kept up to date as code changes.
> **Read `DESIGN.md` before making structural decisions.** This file just tells you
> where things live and how the major pieces fit together, so `DESIGN.md` is easier
> to navigate.
>
> `DESIGN.md` also records earlier implementation phases. Check current code before
> treating an old path or "not implemented" note as the current state.

## What this project is

A personal C++ / DirectX12 learning project (see `README.md`). It ports/extends an
earlier game called **Senzan** (`C:\Users\green\source\C++\Senzan\Senzan`, a separate
repo) — reimplementing its systems from scratch rather than copying code, deliberately
redesigning parts that were rushed in the original (see `DESIGN.md` for specific
before/after comparisons, e.g. `CombatCoordinator`, the `Enemy`/`Boss` split).

## Entry point / lifecycle

- `SourceCode/00_Game/00_GameLoop/WinMain.cpp` → `Main` class (`Main.h/.cpp` in the
  same folder).
- `Main::Create()` owns the engine managers in a fixed order
  (`GameTime`, `MeshManager`, input devices, `DirectX12`, `ImGuiManager`,
  `CameraManager`, `SoundManager`, `CollisionDetector`, `CombatCoordinator`,
  `SceneManager`) and registers them with `ServiceLocator`. It also owns the event
  bus, post-process pipeline and Debug-only tools. Normal startup selects `Title`.
- `Main::Loop()` drains Win32 messages, waits for presentation and the frame's GPU
  resources, then prepares time/input/ImGui and calls `Main::Update()` →
  `Main::Draw()`. Diagnostic modes have additional readiness gates. Keep the frame
  resource wait before animation and mapped-buffer writes, not only before drawing.
- `Main::Release()` stops the Debug bridge first and waits for the GPU before
  destroying scenes. Scenes are released before their renderer/camera services.

## Core patterns used throughout

- **ServiceLocator** (`SourceCode/99_Utility/ServiceLocator/`) — type-keyed registry
  of non-owning pointers to engine managers (`ServiceLocator::Provide<T>(ptr)` /
  `ServiceLocator::Get<T>()`). Used instead of classic Singletons everywhere; managers
  are owned by `Main` (or by a `Scene`, for scene-scoped things) and just *registered*
  here so other code can reach them without threading references through every
  constructor.
- **StateMachine\<T\> / StateBase\<T\>** (`SourceCode/99_Utility/StateMachine/`) — a
  generic finite-state-machine template. Each owner type (`Player`, `Enemy`, `Boss`)
  gets its own state enum + a `*StateBase : public StateBase<T>` adding
  owner-specific helpers, then concrete states under a numbered `State/` subfolder.
  Note: `Boss` inherits from `Enemy` but owns a **separate**
  `StateMachine<Boss>` — `Enemy::m_StateMachine` is private and cannot be reused by a
  subclass, so `Boss` does not actually drive Enemy's own state machine (see
  `DESIGN.md`'s Boss section for the full reasoning).
- **Passkey (Attorney-Client) pattern** — `*AccessKeys.h` files (e.g.
  `CharacterAccessKeys.h`, `PlayerAccessKeys.h`) define small key classes with a
  private constructor, `friend`-ed only to the specific classes allowed to call a
  given setter. Used to gate mutators like `SetMoveVec`, `AddCombo`,
  `SetParryReactionTarget` without making them fully public.
- **Collision system** — `ColliderBase` (Visitor/double-dispatch;
  `SourceCode/00_Game/40_Collision/00_Core/`) with `BoxCollider` / `CapsuleCollider` /
  `SphereCollider` concrete shapes, and `eCollisionGroup` bitflags for who-hits-whom.
  `CollisionDetector` (ServiceLocator-registered) does brute-force O(n²) pairwise
  checks once per frame, invoked from `Main::Update()` **after** `SceneManager::Update()`
  so all Transforms are settled first. `Character::ProcessHits()` polls its own damage
  collider each `Update()` and turns hits into `HitEvent`s automatically; anything
  needing custom per-hit logic (e.g. parry detection) polls its own dedicated collider
  directly instead of relying on that generic path.

## Object hierarchy

```
GameObject          (Transform ownership; Update/Draw virtual hooks)
 └─ MeshObject       (adds mesh rendering)
     └─ Character    (adds HealthSystem, damage/attack CapsuleColliders, ProcessHits())
         ├─ Player
         └─ Enemy
             └─ Boss
```

All under `SourceCode/00_Game/10_Object/`. `Character` is the base every playable/AI
actor derives from; `Enemy` is a from-scratch minimal-AI class (Senzan had no such
class — `Boss` there inherited `Character` directly). See `DESIGN.md` for exactly
what was/wasn't ported from Senzan and why.

## Scenes

- `SourceCode/00_Game/00_Scene/00_Base/SceneBase.h` (pure virtual
  `Initialize/Create/Update/LateUpdate/Draw`) + `SceneManager.h/.cpp` (deferred
  scene-switching — `LoadScene()` only reserves the switch; the actual swap happens at
  the top of the *next* `SceneManager::Update()`, so a scene can never destroy itself
  mid-`Update()`).
- `SourceCode/00_Game/00_Scene/10_Main/MainScene.*` — the main gameplay scene.
- `SourceCode/00_Game/00_Scene/00_Title/TitleScene.h` and `TitleScene.cpp` — title menu and its UI motion.
  Its layout and motion data live in `Data/Json/UI/title_menu_layout.json` and
  `Data/Json/UI/title_menu_motion.json`.
- `SourceCode/00_Game/00_Scene/Ex_Test/AnimationTuning/AnimationTuningScene.*` —
  `_DEBUG`-only scene for animation tuning, reachable via F1 from `MainScene`.

  `SceneManager` also exposes Debug motion-comparison/sequence scenes; their code
  and replay/probe diagnostics are under
  `SourceCode/00_Game/00_Scene/Ex_Test/MotionCompare/`.

`MainScene::Create()` constructs `Player` and `Boss`, starts their asynchronous
model loads and initializes the combat views. CPU parsing runs on the model loader's
worker; `MainScene::AttachReadyModels()` attaches the completed models on the main
thread. `SceneManager::Update()` waits for the GPU before destroying the old scene,
including on retry of the same scene.

## Rendering

- `SourceCode/10_Ggraphic/10_Device/DirectX/` — device, swapchain, command lists,
  frame resources and GPU synchronization.
- `SourceCode/10_Ggraphic/20_Render/` — sprite, particle, light, post-process,
  rewind, primitive and debug rendering.
- `SourceCode/10_Ggraphic/30_Asset/RuntimeModel/MMdl/` — the gameplay model path:
  `MMdlMesh`, `MmdlActor`, `MmdlResource`, `MmdlRenderer` and animation sampling.
  Static runtime models are under `SourceCode/10_Ggraphic/30_Asset/RuntimeModel/Mstc/`.
- `SourceCode/10_Ggraphic/30_Asset/Parser/` — model parsers, including `XParser`.
  PMX/PMD runtime code is retained under `SourceCode/10_Ggraphic/90_Legacy/`; it is
  not the Player/Boss model path in `MainScene`.
- Runtime shaders under `Data/Shader/` use source compilation in Debug and
  precompiled `.cso` files in Release. `scripts/compile-shaders.cmd` is called by
  the Release post-build event. Legacy `.hlsl` under `SourceCode/` is still copied
  in both configurations; do not assume the entire Release output is source-free.

## Cameras

`SourceCode/00_Game/30_Camera/` — `CameraBase` (abstract: position/look/yaw/pitch/FOV,
`Shake()`) with concrete `ThirdPersonCamera` / `LookAtCamera` / `DebugCamera` /
`FirstPersonCamera` / `KeyframeCamera` (scripted one-shot camera sequences, added for
combat cutscenes). `CameraManager` is a name-keyed registry with one active camera at
a time; `PlayOneShot(...)` temporarily switches to a `KeyframeCamera` and restores the
previous camera automatically when it finishes.

## Combat mediation

`SourceCode/00_Game/60_Combat/CombatCoordinator.h` and its `.cpp` mediate interactions that
need to read/write both `Player` and `Boss` at once (currently: parry reaction
positioning). It computes parry choreography and triggers the actor reactions and
camera. Parry placement is applied by the actors' states, not written directly by
the coordinator (see `DESIGN.md`).

`CombatCoordinator` receives `PlayerCombatView` / `BossCombatView` values rather
than concrete actor pointers. Each view wraps a non-owning actor pointer and exposes
position/framing queries and the matching parry-reaction entry point, without adding
interface inheritance to either actor. `PlayerCombatView` also supplies presentation
scale. Ownership remains exclusively with
`MainScene`, which clears the views before destroying its actors.

## Debug tooling (`_DEBUG` only)

`SourceCode/99_Utility/Debug/Imgui/` — ImGui integration (`ImGuiManager`),
plus `DebugHud` (FPS/camera info), `AnimationEditor`,
`ModelPreviewPanel` (Unity-Editor-style always-available model preview, independent
of the active scene). The vendored Dear ImGui library is under `Data/Library/ImGui/`.

## Build system

- MSBuild (`DirectX12.vcxproj`), 4 configs: Debug/Release × Win32/x64 (x64 is the one
  actually used/verified this project cycle).
- The x64 post-build events in `DirectX12.vcxproj` copy models, sound, fonts and
  JSON (`xcopy /D`). Debug also copies `Data/Shader/`; Release calls the shader
  precompile script. `Directory.Build.targets` handles `.hlsl` content rules and
  copies `Data/Image/` into the output.
- `Data/Library/DirectXTex` is a vendored git submodule.
- There is no registered unit/integration test project. Task-specific native CPU
  fixtures exist under `../.ai-project/technical/dispatch/`; these compare selected
  code paths and are not whole-game or rendered-pixel coverage. Build with zero
  warnings and verify in-app behavior when authorized; state runtime limitations
  explicitly (see `docs/coding-rules.md` / `AGENTS.md`).

## Project records worth knowing about

- `DESIGN.md` (root) — the living architecture/decision log. **Update this after any
  non-trivial implementation phase**, matching its existing style (what was built,
  what was deliberately deferred, and why).
- `devlog/YYYY-MM-DD.md` — write-ups of nontrivial bug investigations (root-cause
  narratives), not a changelog. Only add an entry for something that took real
  investigation to track down.
- `README.md` (root) — project blurb + a summary of the external C++/DirectX coding
  standard. See `docs/coding-rules.md` for the AI-agent-facing digest of this.
