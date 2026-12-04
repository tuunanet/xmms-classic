## Project

XMMS is a Linux multimedia audio player built with C and GTK2.
It supports classic WinAmp skins, playlists, equalization, and dynamically loaded plugins.
Stack: C, GTK2, GLib2, GNU Autotools, libtool, and GitHub Actions.

## Commands

| Action | Command |
| --- | --- |
| Configure | `./configure` |
| Run | `./xmms/xmms` |
| Build | `make -j"$(nproc)"` |
| Test | `xvfb-run --auto-servernum make check` |
| Lint | `make lint` |
| Preflight | `make -j"$(nproc)" && xvfb-run --auto-servernum make check && make lint` |
| Distribution gate | `xvfb-run --auto-servernum make distcheck` |
| Package build | `make deb` |
| CI checks | `gh pr checks` |
| Issue tracker | `bd ready`, `bd list --status open`, `bd create "..."` |

## Architecture

`xmms/` contains GTK2 UI code and playback glue.
`libxmms/` provides shared helpers and Unix-socket remote control.
Input, Output, Effect, Visualization, and General plugins load dynamically.
`tests/`, `packaging/`, and `tools/` protect build and release boundaries.

## Conventions

- Use Conventional Commits: `type(scope): imperative description`.
- Follow nearby C style and subsystem-prefixed `snake_case` names.
- Preserve historical compatibility before opportunistic modernization.
- Record plans, decisions, and investigations under `specs/`.
- Run the relevant checks after every change.

## Never

- Never commit directly to `main`.
- Never force-push, rewrite shared history, delete release tags, or alter published releases.
- Never break plugin vtable ABI, exported symbols, socket framing, configuration paths, or skin compatibility.
- Never replace GTK2, Autotools, or historical modules without approved scope.
- Never perform GTK work from background threads.
- Never hold playlist locks across slow I/O.
- Never ignore reproducible build, lint, test, CI, or distribution-gate failures.
- Never commit credentials, binaries, package artifacts, or generated local build output.
- Never publish GitHub Releases automatically.

## Context Routing

| Path | Read first |
| --- | --- |
| `xmms/` | `docs/architecture/ui-interaction.md` |
| `Input/`, `Output/`, `Effect/`, `Visualization/`, `General/` | `docs/architecture/plugin-system.md` and `docs/architecture/processing-pipeline.md` |
| `libxmms/`, `wmxmms/` | `docs/architecture/external-control.md` |

## Agent skills

### Issue tracker

Issues and specs live as beads in this repository's `.beads/` database, managed with the `bd` CLI. See `docs/agents/issue-tracker.md`. Pull requests stay on GitHub (`gh`).

### Triage labels

Default five-role vocabulary: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: one `GLOSSARY.md` plus `docs/adr/` at the repo root. See `docs/agents/domain.md`.

<!-- BEGIN BEADS INTEGRATION v:1 profile:full hash:9c890b20 -->
## Issue Tracking with bd (beads)

**IMPORTANT**: This project uses **bd (beads)** for ALL issue tracking. Do NOT use markdown TODOs, task lists, or other tracking methods.

### Why bd?

- Dependency-aware: Track blockers and relationships between issues
- Git-friendly: Dolt-powered version control with native sync
- Agent-optimized: JSON output, ready work detection, discovered-from links
- Prevents duplicate tracking systems and confusion

### Quick Start

**Check for ready work:**

```bash
bd ready --json
```

**Create new issues:**

```bash
bd create "Issue title" --description="Detailed context" -t bug|feature|task -p 0-4 --json
bd create "Issue title" --description="What this issue is about" -p 1 --deps discovered-from:bd-123 --json
```

**Claim and update:**

```bash
bd update <id> --claim --json
bd update bd-42 --priority 1 --json
```

**Complete work:**

```bash
bd close bd-42 --reason "Completed" --json
```

### Issue Types

- `bug` - Something broken
- `feature` - New functionality
- `task` - Work item (tests, docs, refactoring)
- `epic` - Large feature with subtasks
- `chore` - Maintenance (dependencies, tooling)

### Priorities

- `0` - Critical (security, data loss, broken builds)
- `1` - High (major features, important bugs)
- `2` - Medium (default, nice-to-have)
- `3` - Low (polish, optimization)
- `4` - Backlog (future ideas)

### Workflow for AI Agents

1. **Check ready work**: `bd ready` shows unblocked issues
2. **Claim your task atomically**: `bd update <id> --claim`
3. **Work on it**: Implement, test, document
4. **Discover new work?** Create linked issue:
   - `bd create "Found bug" --description="Details about what was found" -p 1 --deps discovered-from:<parent-id>`
5. **Complete**: `bd close <id> --reason "Done"`

### Quality
- Use `--acceptance` and `--design` fields when creating issues
- Use `--validate` to check description completeness

### Lifecycle
- `bd defer <id>` / `bd supersede <id>` for issue management
- `bd stale` / `bd orphans` / `bd lint` for hygiene
- `bd human <id>` to flag for human decisions
- `bd formula list` / `bd mol pour <name>` for structured workflows

### Sync

bd stores issue history in Dolt:

- Each write auto-commits to Dolt history
- Do not treat `.beads/issues.jsonl` as the sync protocol

**Architecture in one line:** issues live in a local Dolt DB; sync uses `refs/dolt/data` on your git remote; `.beads/issues.jsonl` is a passive export. See https://github.com/gastownhall/beads/blob/main/docs/core-concepts/sync-concepts.md for details and anti-patterns.

### Important Rules

- ✅ Use bd for ALL task tracking
- ✅ Always use `--json` flag for programmatic use
- ✅ Link discovered work with `discovered-from` dependencies
- ✅ Check `bd ready` before asking "what should I work on?"
- ❌ Do NOT create markdown TODO lists
- ❌ Do NOT use external issue trackers
- ❌ Do NOT duplicate tracking systems

For more details, see README.md and https://github.com/gastownhall/beads/blob/main/docs/getting-started/quickstart.md.

## Agent Context Profiles

The managed Beads block is task-tracking guidance, not permission to override repository, user, or orchestrator instructions.

- **Conservative (default)**: Use `bd` for task tracking. Do not run git commits, git pushes, or Dolt remote sync unless explicitly asked. At handoff, report changed files, validation, and suggested next commands.
- **Minimal**: Keep tool instruction files as pointers to `bd prime`; use the same conservative git policy unless active instructions say otherwise.
- **Team-maintainer**: Only when the repository explicitly opts in, agents may close beads, run quality gates, commit, and push as part of session close. A current "do not commit" or "do not push" instruction still wins.

## Session Completion

This protocol applies when ending a Beads implementation workflow. It is subordinate to explicit user, repository, and orchestrator instructions.

1. **File issues for remaining work** - Create beads for anything that needs follow-up
2. **Run quality gates** (if code changed) - Tests, linters, builds
3. **Update issue status** - Close finished work, update in-progress items
4. **Handle git/sync by active profile**:
   ```bash
   # Conservative/minimal/default: report status and proposed commands; wait for approval.
   git status

   # Team-maintainer opt-in only, unless current instructions forbid it:
   git pull --rebase
   git push
   git status
   ```
5. **Hand off** - Summarize changes, validation, issue status, and any blocked sync/commit/push step

**Critical rules:**
- Explicit user or orchestrator instructions override this Beads block.
- Do not commit or push without clear authority from the active profile or the current user request.
- If a required sync or push is blocked, stop and report the exact command and error.

<!-- END BEADS INTEGRATION -->

