---
name: git-commit
description: "Execute a git commit with conventional commit message analysis, intelligent staging, and message generation. Use when the user asks to commit changes, create a git commit, or mentions /git-commit."
license: MIT
---

# Git Commit with Conventional Commits

Follow [the shared AI policy](../../instructions/core-policy.instructions.md) for worktree preservation and commit authorization. This skill's Git safety rules are stricter where stated.

## Overview

Create standardized, semantic git commits using the Conventional Commits specification. Analyze the actual diff to determine appropriate type, scope, and message.

## Use And Boundaries

- Use to analyze an explicitly selected diff and draft a commit message, or to stage/create a commit only when the user explicitly requests those Git actions.
- Writing a message does not authorize staging or committing. A request to review a message does not authorize changing the index or worktree.
- Inspect the staged diff when present. If none is staged, inspect the working-tree diff only to draft a message; do not stage it unless staging was explicitly requested.
- Do not amend, push, change Git configuration, bypass hooks, or repair unrelated hook failures.

## Conventional Commit Format

```
<type>[optional scope]: <description>

[optional body]

[optional footer(s)]
```

## Commit Types

| Type       | Purpose                        |
| ---------- | ------------------------------ |
| `feat`     | New feature                    |
| `fix`      | Bug fix                        |
| `docs`     | Documentation only             |
| `style`    | Formatting/style (no logic)    |
| `refactor` | Code refactor (no feature/fix) |
| `test`     | Add/update tests               |
| `build`    | Build system/dependencies      |
| `ci`       | CI/config changes              |
| `revert`   | Revert commit                  |
| `perf`     | Performance improvement          |
| `chore`    | Maintenance tasks                |

The reference project's optional `.githooks/commit-msg` hook requires both deterministic header
linting and the configured AI review. The linter enforces this type list,
Conventional Commit header syntax, a 72-character subject limit, and body
separation. It does not determine whether the subject accurately describes the
staged changes; the AI review remains responsible for that judgment.
When `.githooks/traceability.json` is present, the same checker also enforces
the opt-in policy documented in `.githooks/README.md`. Do not enable that policy
or install hooks without authorization.

This repository does not currently have that hook, checker, or policy. Do not
claim they are installed or enforceable, and do not install them without approval.

## Breaking Changes

```
# Exclamation mark after type/scope
feat!: remove deprecated endpoint

# BREAKING CHANGE footer
feat: allow config to extend other configs

BREAKING CHANGE: `extends` key behavior changed
```

## Workflow

### 1. Analyze Diff

```bash
# If files are staged, use staged diff
git diff --staged

# If nothing staged, use working tree diff
git diff

# Also check status
git status --porcelain
```

### 2. Stage Files (if needed)

Only when the user explicitly requested staging or requested creation of a commit and staging the requested changes is necessary, stage only the intended files. Ask if the intended set is unclear. Never stage unrelated changes.

```bash
# Stage specific files
git add path/to/file1 path/to/file2

# Stage by pattern
git add *.test.*
git add src/components/*

# Interactive staging
git add -p
```

**Never commit secrets** (.env, credentials.json, private keys).

### 3. Generate Commit Message

Inspect the repository's [Git policy](../../instructions/git-workflow.instructions.md)
and any adopted traceability policy before drafting. In strict mode, read the
canonical records from the staged index, select the most specific applicable
requirement IDs, and add one final `Requirement: <ID>` trailer per ID. Parents
are optional; follow the existing hierarchy. Do not invent IDs or approval.
Implementation and mixed changes require `Approved` requirements; only changes
confined to configured requirement files may reference `Proposed` or
`Deprecated` records.

For unrelated maintenance, use one `Traceability-Exception` and one
`Change-Request` trailer only if the category is allowed and the canonical
change record is approved with that category. Never combine that alternative
with requirement trailers or exempt a type automatically. Ask for a missing ID,
approval, or authorized exception rather than fabricating one.

Analyze the diff to determine:

- **Type**: What kind of change is this?
- **Scope**: What area/module is affected?
- **Description**: One-line summary of what changed (present tense, imperative mood, <72 chars)

Optionally, when the intended changes are staged, hand the full proposed
message and staged diff to the **Commit Review** agent for a read-only `PASS`
or `FAIL: <short reason>` coverage check. In strict mode, include the policy,
referenced records, and available deterministic checker result. It does not
run automatically unless configured through `AI_REVIEW_CMD` in the optional
hook. Do not stage changes solely to enable this review.

When the checker is installed, validate the proposed message file with
`python .githooks/check_commit_message.py <message-file>`. An explicitly
requested strict check should also pass `--policy .githooks/traceability.json`
so a missing policy cannot silently disable it. Report missing tools or records;
the checker verifies trace structure, not semantic relevance or satisfaction.

### 4. Execute Commit

Run a commit command only when the user explicitly requested creation of the commit. If the task was only to draft a message or review a diff, return the proposed message and stop.

```bash
# Single line
git commit -m "<type>[scope]: <description>"

# Multi-line with body/footer
git commit -m "<type>[scope]: <description>\n\n<optional body>\n\n<optional footer>"
```

## Best Practices

- One logical change per commit
- Present tense: "add" not "added"
- Imperative mood: "fix bug" not "fixes bug"
- Reference issues: `Closes #123`, `Refs #456`
- Keep description under 72 characters

## Return

For message drafting, return the full proposed message including trailers and
identify which diff was inspected, the applicable traceability policy, and
checks run or unavailable. For an explicitly requested commit, report the exact
staged scope, commit result, and any hook or validation failure. Preserve trace
trailers in squash or merge messages and validate the actual final message.
Do not claim a commit or staging action occurred unless it did.

## Git Safety Protocol

- NEVER update git config
- NEVER run destructive commands (--force, hard reset) without explicit request
- NEVER skip hooks (--no-verify) unless the user asks
- NEVER force push to main/master
- If a commit fails due to hooks, fix the issue and create a new commit; do not amend
