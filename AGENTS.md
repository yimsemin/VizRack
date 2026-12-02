# VizRack

Portable Windows visualizer. It reads the current render endpoint through WASAPI
shared loopback (monitoring only — never a render client, never changes the
default device) and feeds stereo float32 to one selected built-in visualizer or
one whitelisted visualization VST3. VST audio output is discarded.

Windows x64 only. GDI/GDI+ for rendering. No AppData/registry — all state lives in
the `data/` folder next to the EXE.

`mvmeter2` is a **plug-in catalog id** (TBProAudio mvMeter2) — never rename a
released id.

## Build, test, run

`cmake` / `ctest` are not on `PATH`; use the copy bundled with VS Build Tools:
`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\`

```powershell
cmake --preset vs2026-x64
cmake --build --preset release
ctest --preset release
out\build\vs2026-x64\Release\VizRack.exe --smoke-test   # opens, self-closes, exit 0
```

- Restore the local VST3 SDK with the clone command under “Building and
  packaging” in [README.md](README.md).
- Tests are one file, `tests/test_main.cpp`, with a hand-rolled `CHECK`. Add a case
  as a function and call it from `main()`.
- The GitHub contribution workflow checks PR titles, descriptions, and commit messages.
  Run the build and tests locally.
- Keep the build warning-clean under `/W4 /permissive-`. The project uses
  neither clang-tidy nor clang-format.

## The portability boundary — the one rule that matters

`src/builtin/` is the **only** source of truth for signal analysis, histories,
animation state, scene geometry, scene/palette names and option normalization. It
is standard C++20 with **no** Windows, GDI/GDI+, WASAPI, VST3, DOM, filesystem,
logging or app-lifetime dependency — a future web build compiles it to WebAssembly,
so never add a JS/TS copy of an engine.

- `src/ui/` owns Win32 input, menus, timers, overlay text and GDI+ translation. It
  feeds samples and renders the resulting `DrawList`; it must not re-implement a
  scene formula.
- Changing a `DrawPrimitive` is a cross-renderer contract change: `draw_list.*`,
  the GDI+ renderer and the core tests move in one commit.
- Normalize invalid persisted options inside `setOptions` so every adapter behaves
  the same. Engines take bounded sample batches, do no I/O, and reuse their
  buffers — no steady-state per-frame heap growth (there are regression tests).

The current list of engines and what each owns is the "Code ownership" table in
`docs/BUILTIN_VISUALIZER_CORE.md` — that table is the one place it's written
down; don't re-enumerate it here or anywhere else, just link to it. Broader
component context: `docs/ARCHITECTURE.md`.

## Localization

English (default) and Korean. Every user-facing string in `src/ui/`, `src/app.cpp`
and `src/main.cpp` resolves through `core/i18n` — add a
`VIZRACK_STR(Id, "English", "한국어")` row to `src/core/i18n_strings.inc` and use
`trw(Str::Id)` / `tr`. Never write a raw user-facing `L"..."` in a menu, dialog,
overlay or the window title — this includes each built-in visualizer's overlay
caption (its title, tagline and control hint), which are equally in scope: reuse
`Str::HintRightClickOptions` ("RIGHT CLICK: OPTIONS") for that hint instead of
inventing a new string per engine — every built-in visualizer's own state
(scene, palette, style, sensitivity, …) is set through its right-click menu, so
this is the one hint every engine needs. Diagnostics
(logger and `error`/status strings from `src/core`, `src/platform`, `src/vst`)
stay English. The one exception is scene/palette names sourced from `src/builtin/`
engine code (e.g. art visualizer scene names, spectrum3d style/palette names) —
those stay English because they live in the portable core, which must not depend
on `core/i18n` (see the portability boundary above). Mechanism:
`docs/ARCHITECTURE.md` ▸ Localization.

`README.md` is canonical. `README.ko.md` mirrors only the sections its own header
lists — when you change one of those sections, update `README.ko.md` in the same
commit.

Use one term per concept and quote buttons, menu items and commands by their
displayed names. If terminology has caused confusion, record it in one glossary
under `docs/`. Keep branching, retries and view selection independent of
displayed text. Use stable English error identifiers or exit codes. Give each
catalog entry a semantic key, use matching placeholders in both languages and
translate complete messages instead of assembling sentence fragments.

## UI conventions

Show the current state, including progress, completion or an empty result when
applicable, so a first-time user can tell what is happening. Use consistent terms
and units and keep implementation terms out of the interface. Prefer typography
and consistent spacing to boxes for grouping. Use text at least 12 pt, wrap
Korean at word boundaries and use Windows system fonts and local assets.

## UI conventions for a new built-in visualizer

When adding a new built-in visualizer, follow the pattern the existing seven
share (`docs/ARCHITECTURE.md` ▸ UI conventions for the details):

- **Menu**: add one `PluginKind::builtIn` catalog entry. It appears as a single
  clickable item directly under Plug-in — no submenu, no confirmation step, since
  a built-in needs no file/folder to select first. That behavior is generic in
  `MainWindow::createMenus`; a new built-in gets it for free.
- **Overlay font**: use `overlayTitleFont()` / `overlaySmallFont()` from
  `src/ui/overlay_font.h` — never a locally declared `Gdiplus::Font`. Wrap a
  stylized title (a plugin display name drawn in caps) with `overlayCaps()`.
- **Overlay strings**: every caption goes through `core/i18n` (see Localization
  above) — reuse the shared hint strings where the control scheme matches.
- **Overlay visibility**: keep a `showOverlay_` member (default `true`), a
  `setShowOverlay(bool)` setter, and skip the `drawOverlay` call in `paint()`
  when it is false, so `Settings::showOverlayText` (View ▸ Show overlay text)
  can hide it. Wire the setter into `App::applyOverlayVisibility`.
- **Right-click sets visualizer state**: every per-visualizer setting (scene,
  palette, sensitivity, view angle, …) is reachable through its right-click
  menu. A direct-manipulation gesture (e.g. dragging to rotate) is an extra way
  to change the same value, never the only way.
- **Register the engine**: add one row to the "Code ownership" table in
  `docs/BUILTIN_VISUALIZER_CORE.md` — that table is the single place the
  engine list is written down (see "The portability boundary" above), so this
  is the only doc edit adding an engine requires. Also add a bullet to that
  doc's "shared surface" list if the new engine owns any option/animation
  rule worth calling out, mirroring the existing entries' style.

## Dialogs never make noise

Every `MessageBoxW` call passes `MB_OK` / `MB_YESNOCANCEL` alone, with **no**
`MB_ICON*` flag — an icon flag makes Windows play its system alert sound, which
is jarring while listening to music. This applies to every dialog, present and
future: error, warning and info alike.

## Keep the EXE small

No UI, DSP or serialization framework for what the standard library and Win32
already cover. Settings are hand-written JSON in `core/settings.cpp`. Optimize only
against a measurement.

Local audio reference materials live in the Git-ignored `local-reference/`
folder at the project root. Keep the files and their names out of Git.

## Branching, commits, releases

`main` is the only long-lived branch. Commit once `cmake --build`, `ctest` and
`--smoke-test` pass. `CHANGELOG.md` is the source of truth for release notes.

Full rules — parallel work, the merge procedure, commit conventions, the release
runbook — are in **`docs/RELEASE_PROCESS.md`**; changelog wording is in
`docs/RELEASE_NOTES_STYLE.md`. Do **not** bump `project(VizRack VERSION …)`, tag,
or run `gh release` during normal development — release runbook only, on the
user's explicit approval of a version.

Deeper design docs: [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md),
[`docs/BUILTIN_VISUALIZER_CORE.md`](docs/BUILTIN_VISUALIZER_CORE.md),
[`docs/RELEASE_PROCESS.md`](docs/RELEASE_PROCESS.md).

<!-- ysm-baseline:start rev=2270854182 -->
## 공통 작업 규칙

이 구역은 [`ysm-skills` 프로젝트 적용 표준](https://github.com/yimsemin/ysm-skills/blob/main/baseline/project-standard.md)에 따라 갱신한다. 프로젝트 고유 규칙과 채택한 [조건부 기준](https://github.com/yimsemin/ysm-skills/blob/main/baseline/conditional-rules.md)은 관리 구역 밖에 둔다.

- Git 훅은 `core.hooksPath=.githooks`로 활성화한다. 커밋 메시지와 PR 제목·본문에는 기여자와 봇 모두 AI 표식·트레일러를 넣지 않는다. PR이 필요한 보호 브랜치에서는 GitHub 기여 검사를 필수로 둔다.
- 저장소 내부 작업 브랜치는 `feat/`, `fix/`, `docs/`, `chore/`, `ci/` 뒤에 kebab-case를 권장한다. 커밋·PR 제목은 `<type>(<선택 scope>): <요약>` 형식을 따른다.
- `main`과 `develop`은 PR로 갱신한다. `main`의 첫 커밋과 쓰기 권한자가 한 명인 저장소의 직행 선언은 예외다. 보호 브랜치와 태그의 강제 변경은 팀의 승인과 [표준에 명시된 보호 절차](https://github.com/yimsemin/ysm-skills/blob/main/baseline/project-standard.md#git-예외와-프로젝트별-설정)를 따른다.
- Dependabot이 지원하는 의존성 또는 외부 GitHub Actions를 실제로 사용하는 활성 저장소에는 Dependabot을 설정한다. Dependabot PR은 유지관리자가 검토 후 승인해 병합하고 작업 브랜치를 정리한다. 자동 병합은 금지한다.
- 프로젝트 전용 의존성, 가상환경, 캐시와 생성물을 프로젝트 폴더에 둔다. 폴더를 삭제하면 프로젝트 전용 설치물과 파일도 함께 삭제되는 구성을 유지한다.
- 비밀값과 개인·운영 데이터는 Git에 넣지 않는다. GitHub Actions는 기본 읽기 권한을 쓰고 필요한 작업에만 쓰기 권한을 준다. 포크 PR에 시크릿을 노출하지 않는다.
<!-- ysm-baseline:end -->
