---
description: "Use when branching, staging, committing, or making repository-wide metadata changes in this project."
---

# Git Workflow

## Terminal Usage

- Always use `git --no-pager` for commands that may open a pager (e.g., `git --no-pager log`, `git --no-pager diff`, `git --no-pager show`).
- Never modify global git configuration (`git config --global`). All configuration changes must be scoped to the repository (`git config --local`) and require explicit user approval.

## Branching

- This repository does not encode a mandatory branching model in source. Follow the user's requested branch or the existing repository workflow instead of inventing one.
- Keep repository-meta changes to `.github/`, `.ai/agents/`, `Agents.md`, and `build.md` separate from unrelated feature work when practical.

## Commits

- Keep commits focused and coherent.
- Use Conventional Commit messages for future commits; do not rewrite history.
- Commit messages should describe what changed and why, without padding or noting what did not change.
- The reference project's traceability hook and checker are not installed here; their adoption and activation require a separate approved plan.
- When `.githooks/traceability.json` is adopted, include final `Requirement: <ID>` trailers using real, most-specific applicable IDs. Follow the optional `.githooks/README.md` policy and run its checker; never invent IDs or treat a trace link as proof of satisfaction.
- Maintenance exceptions require an allowed category and an approved canonical change record. Do not silently exempt a commit type, alter approval status, or weaken the policy to pass a gate.
- Never amend commits or rewrite git history without an explicit request from the user. Only use `git commit --amend` or `git rebase` when specifically asked.

## Pre-commit Rule

- All mandatory validation listed in `build.md` should pass before commit.
- Any commit that introduces new behavior should include tests for that behavior in the relevant supported test surface.
- Pure documentation or instruction-file changes may use narrower validation, but do not claim runtime validation that was not run.
