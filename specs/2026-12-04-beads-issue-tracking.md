# Plan: beads as the issue tracker

Date: 2026-12-04
Status: Done

## Goal

Move agent-facing issue tracking for this repository from GitHub issues
(`gh`) to [beads](https://github.com/gastownhall/beads) (`bd`), so issues live
in the repository, carry dependencies natively, and travel with a clone.

## Decisions

- **Storage is committed.** `.beads/` (config, hooks, metadata, exported
  `issues.jsonl`) is tracked by git. The Dolt database under
  `.beads/embeddeddolt/` is excluded by `.beads/.gitignore`; `.beads/` is the
  source of truth and `.beads/issues.jsonl` is a passive export
  (`export.auto` is enabled so the export refreshes on write).
- **Issue IDs** use the `xmms-gtk4-<hash>` prefix configured in
  `.beads/config.yaml`.
- **GitHub stays the public face for humans.** `SECURITY.md`,
  `docs/manual.md`, `CONTRIBUTING.md`, and `.github/` issue/PR templates are
  unchanged; pull requests, CI (`gh pr checks`), and releases still run on
  GitHub. Beads issues that mirror GitHub issues record the number with
  `--external-ref gh-<n>`.
- **Agent routing moves entirely to `bd`.** `AGENTS.md`,
  `docs/agents/issue-tracker.md`, `docs/agents/triage-labels.md`, and
  `CONVENTIONS.md` now describe `bd` operations. The five triage roles keep
  their existing label strings, applied with `bd tag`.
- **Integration footprint is minimal.** `bd init` also installs Claude Code,
  Codex, and Cursor integrations (`CLAUDE.md`, `.claude/`, `.codex/`,
  `.cursor/`); those were removed. What remains is `.beads/`, the OpenCode
  section in `AGENTS.md` (`bd setup opencode`), and the project skill at
  `.agents/skills/beads/`.
- **Git hooks** from `bd hooks install` (pre-commit, pre-push, post-merge,
  post-checkout, prepare-commit-msg) are local to `.git/hooks` and are not
  part of the repository.

## Verification

- `bd context` resolves repo root and database `xmms_gtk4`.
- Create → `bd dep add` → `bd blocked` → `bd ready` → `bd delete --force`
  exercised end to end, then the probe beads were removed (`bd status` shows
  0 issues).
- `bd setup opencode --check` reports the `AGENTS.md` section current.

## Follow-up

- When a git remote is added, run `bd dolt push` so issue history syncs via
  `refs/dolt/data`.
