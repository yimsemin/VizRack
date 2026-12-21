# VizRack branching, commits and releases

## Branches

| Branch | Purpose |
| --- | --- |
| `main` | The only long-lived branch. Protected: changes land only through a squash-merged PR. Every release is tagged `vX.Y.Z` (annotated) on a `main` commit. |
| `<type>/<slug>` | One branch per unit of work, cut from an up-to-date `origin/main`. See the [shared rules](../AGENTS.md#공통-작업-규칙) for branch names. |

## Parallel work

Several branches can be in flight at once. Keep them independent:

- **One worktree per branch.** Run `git worktree add -b <type>/<slug> "<worktree-path>" origin/main`
  with a new checkout path. Each worktree has its own `out/` and `tmp/` directories.
  To reuse an existing VST 3 SDK checkout, pass `-DVIZRACK_VST3_SDK_PATH=<path>`
  to CMake as described in [Building and packaging](../README.md#building-and-packaging).
- **Never merge one branch into another.** Each branch stays a clean delta against
  `main`. When `main` moves, `git fetch origin && git rebase origin/main` on the
  branch and resolve conflicts there.
- **Sequence shared-contract changes.** If two in-flight branches both need to
  touch `src/builtin/` public headers, `draw_list.*`, the catalog registration or
  `src/core/i18n_strings.inc`, land one first and rebase the other onto the new
  `main` — do not develop the conflicting halves in parallel.

## Local verification

For Windows app or build changes, run the Release build, CTest and smoke test
on the working branch. The commands are in [Building and packaging](../README.md#building-and-packaging).
For prose-only changes, check the edited files and their links locally.

## Merging a finished branch

1. `git fetch origin`; on the branch, `git rebase origin/main`.
2. Resolve conflicts. A `CHANGELOG.md` `## [Unreleased]` conflict is expected when
   several branches added notes — keep every side's bullets.
3. Repeat the relevant [local checks](#local-verification) on the rebased tip.
4. Push the branch and open a PR to `main`; squash-merge it (the PR title becomes
   the commit subject). Merge commits and rebase merges are disabled.
5. Delete the branch (local + `origin`) and `git worktree remove` its worktree.

## Commits

- One logical, self-contained change per commit. Do not batch unrelated work
  into one commit, and never commit `out/`, `tmp/` or other build artifacts.
- Prefer English and the imperative mood for commit and PR titles. Follow the
  title format, types and length in the [local commit hook](../.githooks/commit-msg).
- The changelog is **not** derived from commit subjects. Any commit that changes
  what a user sees also edits `## [Unreleased]` in `CHANGELOG.md` in the same
  commit; internal commits (`refactor` / `docs` / `test` / `build` / `chore`)
  touch nothing there. See `docs/RELEASE_NOTES_STYLE.md` for how entries are
  worded.
- Optional body explains the *why*, wrapped near 72 columns.

## Cutting a release

Get explicit approval for the version before changing it, tagging or publishing.
Run the release checks manually on Windows.

1. On a `chore/release-vX-Y-Z` branch cut from `origin/main`, make sure
   `## [Unreleased]` in `CHANGELOG.md` reads the way the release should,
   including the italic one-line lead under the heading.
2. Bump `project(VizRack VERSION X.Y.Z ...)` in `CMakeLists.txt`.
3. Run the Release build, local checks and packaging commands in
   [Building and packaging](../README.md#building-and-packaging).
4. Generate the notes:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\scripts\generate-release-notes.ps1
   ```

   The script reads the version from `CMakeLists.txt`, promotes `[Unreleased]` to
   `[X.Y.Z] - <date>` in `CHANGELOG.md`, refreshes the compare links, and writes
   `docs/release-notes/X_Y_Z.md` (that section plus a download/requirements
   footer with the SHA-256 filled in). Read the note once and fix any wording the
   script could not. It never invents entries.
5. Commit the version bump, changelog and generated note
   (`chore(release): vX.Y.Z`), push, and squash-merge the PR into `main`.
6. Fetch `origin/main` and identify the release PR's squash commit. Set
   `$releaseCommit` to that commit's SHA before tagging it.

   ```powershell
   git fetch origin
   git log --oneline origin/main
   $releaseCommit = 'REPLACE_WITH_SQUASH_COMMIT_SHA'
   git tag -a vX.Y.Z -m "VizRack vX.Y.Z" $releaseCommit
   git push origin refs/tags/vX.Y.Z
   ```

7. Publish:

   ```powershell
   gh release create vX.Y.Z `
       --verify-tag `
       --title "VizRack vX.Y.Z" `
       --notes-file docs/release-notes/X_Y_Z.md `
       tmp/package/VizRack-win-x64.zip
   ```

8. Keep the published build in `out/release/`:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\scripts\package.ps1 -Promote
   ```
