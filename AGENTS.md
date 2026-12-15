# VizRack

Portable Windows visualizer. It reads the current render endpoint through WASAPI
shared loopback (monitoring only — never a render client, never changes the
default device) and feeds stereo float32 to one selected built-in visualizer or
one whitelisted visualization VST3. VST audio output is discarded.

Windows x64 only. Direct2D and GDI/GDI+ for rendering. No AppData/registry — all state lives in
the `data/` folder next to the EXE.

`mvmeter2` is a **plug-in catalog id** (TBProAudio mvMeter2) — never rename a
released id.

## Build, test, run

Follow [Building and packaging](README.md#building-and-packaging) for the SDK
checkout, build and local checks.
- Tests are one file, `tests/test_main.cpp`, with a hand-rolled `CHECK`. Add a case
  as a function and call it from `main()`.
- Keep the build warning-clean under `/W4 /permissive-`. The project uses
  neither clang-tidy nor clang-format.

## The portability boundary — the one rule that matters

`src/builtin/` is the **only** source of truth for signal analysis, histories,
animation state, scene geometry, scene/palette names and option normalization. It
is standard C++20 with **no** Windows, GDI/GDI+, WASAPI, VST3, DOM, filesystem,
logging or app-lifetime dependency — a future web build compiles it to WebAssembly,
so never add a JS/TS copy of an engine.

- `src/ui/` owns Win32 input, menus, timers, overlay text and renderer translation. It
  feeds samples and renders the resulting `DrawList`; it must not re-implement a
  scene formula.
- Changing a `DrawPrimitive` is a cross-renderer contract change: `draw_list.*`,
  both Windows renderers and the core tests move in one commit.
- Normalize invalid persisted options inside `setOptions` so every adapter behaves
  the same. Engines take bounded sample batches, do no I/O, and reuse their
  buffers — no steady-state per-frame heap growth (there are regression tests).

The current list of engines and what each owns is the "Code ownership" table in
`docs/BUILTIN_VISUALIZER_CORE.md` — that table is the one place it's written
down; don't re-enumerate it here or anywhere else, just link to it. Broader
component context: `docs/ARCHITECTURE.md`.

## Localization

- **Translate interface copy.** Commands, options, descriptive visualizer titles,
  hints, statuses and dialogs in `src/ui/`, `src/app.cpp` and
  `src/main.cpp` use `VIZRACK_STR(Id, "English", "한국어")` in
  `src/core/i18n_strings.inc` and resolve through `trw(Str::Id)` / `tr`.
  Reuse the same string ID wherever the same title or command appears. Use
  `Str::HintRightClickOptions` for the canvas hint.
- **Keep preset names in English.** A name that identifies an authored scene,
  style, or color palette comes from `src/builtin/` and uses the same name
  in menus and on-screen status in both languages. For example, the option
  category “색상 팔레트” is translated and the choice “HATSUNE MIKU” is English.
  The title of a built-in tool follows the interface or proper-name rule even
  when its engine style has a similarly worded preset name.
- **Keep official names, units and user data verbatim.** Use a single official
  spelling for product, artist, work, organization and standard names across
  languages. Localize the surrounding text. Keep Hz, kHz, dB and ms consistent,
  including the space after a number (for example, `150 ms`). Preserve names
  supplied by Windows or the user, including device names and file names.
- **Keep diagnostics in English.** Logs and reported error details from
  `src/core`, `src/platform` and `src/vst` stay English. Localize the dialog
  title and any user instructions.

See [Localization](docs/ARCHITECTURE.md#localization) for the mechanism.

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

When adding a new built-in visualizer, follow the
[UI conventions](docs/ARCHITECTURE.md#ui-conventions).

- **Menu**: add one `PluginKind::builtIn` catalog entry. It appears as a single
  clickable item directly under Plug-in — no submenu, no confirmation step, since
  a built-in needs no file/folder to select first. That behavior is generic in
  `MainWindow::createMenus`; a new built-in gets it for free.
- **Overlay font**: use `overlayTitleFont()` / `overlaySmallFont()` from
  `src/ui/overlay_font.h` — never a locally declared `Gdiplus::Font`. Wrap a
  stylized title (a plugin display name drawn in caps) with `overlayCaps()`.
- **Overlay strings**: every caption goes through `core/i18n` (see Localization
  above). Show the tool name, relevant state, attribution and control hints.
  Reuse the shared hint strings where the control scheme matches.
- **Overlay visibility**: keep a `showOverlay_` member (default `true`), a
  `setShowOverlay(bool)` setter, and skip the `drawOverlay` call in `paint()`
  when it is false, so `Settings::showOverlayText` (View ▸ Show overlay text)
  can hide it. Wire the setter into `App::applyOverlayVisibility`.
- **One options menu per visualizer**: canvas right-click and View ▸ Visualizer
  options open the same menu. Put tool controls first and finish with the
  shared Rendering and Restore default options items. Use the shared palette
  menu for color choices and show the current selection. Give a data action
  such as Clear analysis history its own label and keep it near related
  controls. Any setting changed by a gesture must also be reachable in the menu.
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
against a [repeatable measurement](docs/verification.md#rendering-comparison).

Local audio reference materials live in the Git-ignored `local-reference/`
folder at the project root. Keep the files and their names out of Git.

## Branching, commits, releases

Follow the [release process](docs/RELEASE_PROCESS.md) for parallel work, local
verification, PRs and releases.

<!-- ysm-baseline:start rev=3062316474 -->
## 공통 작업 규칙

이 구역은 [`ysm-skills` 프로젝트 적용 표준](https://github.com/yimsemin/ysm-skills/blob/main/baseline/project-standard.md)에 따라 갱신한다. 프로젝트 고유 규칙과 채택한 [조건부 기준](https://github.com/yimsemin/ysm-skills/blob/main/baseline/conditional-rules.md)은 관리 구역 밖에 둔다.

- Git 훅은 `core.hooksPath=.githooks`로 활성화한다. 커밋 메시지와 PR 제목·본문에는 기여자와 봇 모두 AI 표식·트레일러를 넣지 않는다.
- 저장소 내부 작업 브랜치는 `feat/`, `fix/`, `docs/`, `chore/`, `ci/` 뒤에 kebab-case를 권장한다. 커밋·PR 제목은 `<type>(<선택 scope>): <요약>` 형식을 따른다.
- `main`과 `develop`은 PR로 갱신한다. `main`의 첫 커밋과 쓰기 권한자가 한 명인 저장소의 직행 선언은 예외다. 보호 브랜치와 태그의 강제 변경은 팀의 승인과 [표준에 명시된 보호 절차](https://github.com/yimsemin/ysm-skills/blob/main/baseline/project-standard.md#git-예외와-프로젝트별-설정)를 따른다.
- Dependabot이 지원하는 의존성 또는 외부 GitHub Actions를 실제로 사용하는 활성 저장소에는 Dependabot을 설정한다. Dependabot PR은 유지관리자가 검토 후 승인해 병합하고 작업 브랜치를 정리한다. 자동 병합은 금지한다.
- 프로젝트 전용 의존성, 가상환경, 캐시와 생성물을 프로젝트 폴더에 둔다. 폴더를 삭제하면 프로젝트 전용 설치물과 파일도 함께 삭제되는 구성을 유지한다.
- 비밀값과 개인·운영 데이터는 Git에 넣지 않는다. GitHub Actions는 기본 읽기 권한을 쓰고 필요한 작업에만 쓰기 권한을 준다. 포크 PR에 시크릿을 노출하지 않는다.
<!-- ysm-baseline:end -->
