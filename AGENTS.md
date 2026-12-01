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
- No CI, no clang-tidy/clang-format. Warnings are `/W4 /permissive-` — keep the
  build warning-clean.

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

## Branching, commits, releases

<!-- ysm:commit-lang=en -->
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

<!-- ysm-baseline:start rev=2152269086 -->
## 공통 작업 규칙

이 구역은 공통 규칙을 적용할 때 자동 갱신된다. 이 구역과 관리 파일(`.githooks/`의 `commit-msg`·`pre-commit`·`pre-push`, PR 템플릿)의 변경·점검은 [출처 저장소](https://github.com/yimsemin/ysm-skills)에 요청한다. 프로젝트 고유 규칙은 마커 밖에 쓴다. `develop`·UI·사용자 문구·로컬 서버가 있으면 출처의 [조건부 규칙](https://github.com/yimsemin/ysm-skills/blob/main/baseline/conditional-rules.md) 중 필요한 내용을 마커 밖에 둔다. 충돌하면 공통 규칙을 우선하되, 프로젝트 규칙에 분명한 이점이 있으면 유지하고 애매하면 사용자에게 묻는다. Git 예외는 이 구역에 정한 선언에 한정한다. 소통·판단·검증은 전역 지침을 따른다. 스킬은 설치되어 있으면 쓰고, 없으면 이 규칙을 따른다. 스킬 절차를 프로젝트 문서에 복사하지 않는다.

### Git

#### 승인과 보호

- stage·commit·push·PR·merge는 사용자가 요청할 때만 한다. 승인은 그 요청에만 유효하며, 프로젝트 구역에 선언한 상시 승인은 예외다. 사용자 소유가 아닌 브랜치에 푸시하려면 사용자 요청이 필요하다.
- force push, 푸시한 이력 수정, 브랜치·태그 강제 삭제, 공유 브랜치의 `reset --hard`는 사용자가 이 대화에서 직접 요청해야 한다. 보호 브랜치·태그에는 `YSM_ALLOW_FORCE=1`이 필요하다. 이미 푸시한 작업 브랜치의 재작성은 `--force-with-lease`로만 한다. 푸시 전 로컬 amend·fixup은 가능하다. `--no-verify`로 훅을 우회하지 않는다.
- `main`과 `develop`(있는 경우)은 PR로만 갱신한다. 첫 커밋과 아래 직행 선언이 `main`의 예외다. 커밋·푸시 전에 `core.hooksPath`를 확인하고 필요하면 `git config core.hooksPath .githooks`를 실행한다. 전용 푸시 검사는 `.githooks/pre-push.local`에 둔다.
- Git 예외는 프로젝트 구역에 한 줄씩 선언한다. `<!-- ysm:direct-main -->`과 이유는 쓰기 권한자가 한 명인 저장소에만 둔다. 이 선언은 `main` 직접 커밋·푸시만 허용한다. 커밋·PR 제목 언어는 `<!-- ysm:commit-lang=ko -->` 또는 `<!-- ysm:commit-lang=en -->`로 선언한다(봇 제외).

#### 작업 브랜치와 병합

- 작업 브랜치(`feat/`·`fix/`·`docs/`·`chore/`·`ci/` + kebab-case)는 대상 저장소의 최신 대상 브랜치에서 만든다. 병렬 작업은 브랜치마다 `git worktree`로 분리한다. PR을 열거나 갱신하기 전에 대상 브랜치의 최신 상태를 반영해 검증한다.
- `develop`은 Cloudflare Pages로 배포하거나 사용자가 요청할 때 두고 이유를 프로젝트 구역에 쓴다. 있으면 작업 브랜치를 만들거나 병합하기 전에 프로젝트 구역(없으면 조건부 규칙)의 `develop` 규칙을 확인한다.
- `develop`이 없으면 `main`에 squash 병합한다. squash 메시지는 PR 제목과 본문을 쓴다. rebase 병합은 금지한다. 끝난 작업 브랜치는 로컬·원격에서 지우고 장기 브랜치는 유지한다. 푸시·병합까지 맡으면 로컬·원격이 일치하고 미커밋 변경이 없는 상태로 마친다.

#### 커밋·PR·릴리스

- 커밋은 의미 단위로 만들고, 같은 목적의 후속 수정은 푸시 전에 amend·fixup으로 합친다.
- 제목은 `<type>(<선택 scope>): <요약>`, 72자 이내로 쓰고 마침표로 끝내지 않는다. 허용 type은 `.githooks/commit-msg`를 따른다. 호환을 깨는 변경은 콜론 앞에 `!`를 붙인다. 필요한 이유는 커밋 본문에 쓴다. GitHub 병합에는 로컬 훅이 실행되지 않으므로 PR 제목에도 같은 기준을 확인한다.
- PR 본문은 `.github/pull_request_template.md`를 따르고 생성 후 확인한다. 커밋 메시지와 PR 본문에서 AI 생성 표식과 co-author 트레일러를 뺀다.
- 버전은 설치·다운로드·재현·배포에 구분이 필요할 때만 쓰고, 아니면 태그·CHANGELOG·GitHub Release를 두지 않는다. 쓰는 프로젝트는 변경 이력의 원본(`CHANGELOG.md` 또는 Release 본문)을 프로젝트 구역에 정한다. `CHANGELOG.md`면 사용자가 알아야 할 변경을 그 PR(직행이면 커밋)에서 `[Unreleased]`에 적는다.
- 버전 변경과 릴리스는 사용자가 요청할 때만 하고 버전·변경 이력·annotated 태그(기존 형식, 없으면 `vX.Y.Z`)·GitHub Release를 함께 반영한다(`release-project`).

### 안전

- 공개 가능한 저장소를 유지한다. `.env`, 키·토큰, 개인정보, 개인 절대경로, 개인 취향·운영 데이터, 실제 업무 문서를 저장소에 넣거나 읽어 출력하지 않는다. 환경변수 예시는 값이 없는 `.env.example`만 둔다.
- GitHub Actions는 최상위에 `permissions: contents: read`를 두고 필요한 job에만 쓰기 권한을 준다. `pull_request_target` 사용과 포크 PR에 시크릿 노출을 금지한다.

### 문서

- 루트에는 `README.md`·`AGENTS.md`·`LICENSE`처럼 관례상 필요한 파일만 두고 나머지 문서(사용자가 넣은 입력 문서 포함)는 `docs/`에 둔다.
- 규칙과 사실은 한 곳에 쓰고, 다른 곳에서는 필요할 때만 링크한다. 문서 역할을 나누고 기존 문서에 합치는 것을 우선한다. README는 개요·사용법을, 로드맵은 남은 일만 담되, 전체 기능표(완료·개발 예정·계획 없음)는 둘 수 있고 그 아래 세부 설명은 개발 예정만 쓴다. 날짜를 붙인 현재 수준 표는 두지 않는다.
- `CONTRIBUTING.md`는 외부 기여자용 최소 안내만 둔다.
- 다음에도 쓸 교훈만 문서나 스킬에 남긴다.

### 코드와 테스트

- 중요한 동작과 회귀를 테스트한다. 극단 상황·중복·구현 세부 테스트는 제외하며 빠른 실행만으로 테스트를 남길 이유가 되지 않는다. 통과를 위해 기대값을 현재 결과에 맞추지 않는다.
- 변경으로 쓰지 않게 된 코드·스타일·의존성·테스트는 함께 지운다.

### 의존성과 환경

- 의존성·가상환경·캐시·데이터·설정·로그·결과물을 프로젝트 안에 두어 폴더만으로 복원할 수 있게 한다. 전역·스크래치패드·에이전트 메모리 등 폴더 밖 저장은 사용자가 명시적으로 고른 경우만 허용한다. 작업 중 만들고 지우는 임시 파일은 예외다. 개인·운영 데이터는 폴더 안에 두되 Git에서 제외한다.
- Node 도구는 `package.json`의 `devDependencies`와 `npx`, Python은 `uv`와 프로젝트 `.venv`를 쓴다. 런타임 버전은 `.node-version`과 `.python-version`에만 고정한다. Node는 새로 정할 때 최신 LTS 메이저, Python은 의존성이 모두 지원하는 최신 안정 마이너까지 적는다. 최신 패치는 설치 도구가 받는다. `mise.toml`은 두지 않는다.
- 매니페스트나 워크플로가 있는 활성 저장소에는 출처의 `baseline/dependabot.yml`을 복사해 `.github/dependabot.yml`을 둔다(보관했거나 1년 넘게 커밋이 없으면 제외). Dependabot PR은 요청 시에만 병합하고 해당 브랜치를 지운다. 자동 병합은 금지한다.
- macOS와 Windows에서 동작하는 경로와 LF를 쓴다(`.cmd`는 CRLF).

### 점검

- 방향 전환·큰 변경·커밋 묶음·릴리스 뒤에는 요청이 없어도 바뀐 범위의 문서(낡은 정보·중복·모순·사족, `audit-docs`), 코드·테스트(구조·중복·미사용, 단언 없거나 항상 통과하는 테스트, `tidy-code`), 사용자 문구(`audit-messages`)를 점검한다. 이번 변경이 만든 문제는 고쳐 보고하고, 그 밖의 문제는 제안만 한다. 언어 추가 전에도 문구를 점검한다.
<!-- ysm-baseline:end -->
