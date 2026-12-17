---
name: bootstrap-update
description: 'Use when the user explicitly requests a preview or update of bootstrap-managed files in a consumer repository; application still requires explicit authorization.'
---

# Bootstrap Update For A Consumer

Follow [the shared AI policy](../../instructions/core-policy.instructions.md).

This repository currently has no bootstrap manifest or upstream sync tools.
Managed updates require a separate bootstrap checkout and a valid manifest;
report these missing prerequisites rather than claiming that updates are available.

## Use And Boundaries

- Use for an explicitly requested consumer update. Preview and planning are read-only; never overwrite consumer files or write its manifest without explicit authorization.
- Preserve customizations and local changes. Never delete files, silently initialize or install a manifest, change Git configuration, or perform Git operations that alter state.
- The upstream tools and migration guides are authoritative. They require a local bootstrap Git checkout with the target, recorded source, and per-file baseline tags available. Stop if the checkout, required tags, or consumer manifest is absent; ask for an authorized resolution. For an initial adoption without a manifest, use [bootstrap-adopt](../bootstrap-adopt/SKILL.md).

## Procedure

1. Establish consumer root, upstream checkout, target tag, manifest and recorded source tag, approved actions, and relevant local worktree changes. Read upstream `MIGRATIONS.md`, applicable transition guides, and `BOOTSTRAP-MANIFEST.md`; inspect the consumer's guidance and `build.md`. The sync tool uses `<consumer>/bootstrap-manifest.json`; stop if it is absent.
2. From the upstream checkout, run read-only previews (substitute actual paths and tag):

   ```sh
   python scripts/plan_migration.py <consumer> --target-tag <tag> --upstream-repo <upstream> --json
   python scripts/sync_bootstrap.py status <consumer> --target-tag <tag> --upstream-repo <upstream> --json
   ```

   The planner covers manifest entries; status also detects new catalogued paths. Inspect customizations, conflicts, skipped and removed paths, missing files, collisions, and the applicable migration guidance. Present a file-by-file plan and stop for explicit apply authorization.
3. If apply is authorized, run `python scripts/sync_bootstrap.py update <consumer> --target-tag <tag> --upstream-repo <upstream> --dry-run` first and inspect its output together with the status plan. The actual update can update clean managed files, add new catalogued files, create `.upstream` conflict sidecars, and rewrite the manifest; dry-run output does not list every plan entry and may not list sidecars it would create. Compare status and dry-run with the approved paths and effects; if any effect exceeds authorization, stop and ask rather than run the bulk update. Customized or locally changed files require manual review, not overwrite; existing differing sidecars are retained. Removed and skipped paths are not deleted.
4. Only when all actual update effects are approved, run the same update command without `--dry-run`. Do not automatically merge sidecars or resolve collisions. Check the resulting files and manifest, rerun read-only status, and have Verify run authorized consumer checks and applicable migration verification. Report failures or unavailable checks without hiding them.

## Output

Report source and target tags, checkout and consumer, preview commands and file-by-file decisions, authorized and actual changes including manifest and sidecars, skipped/new/removed paths and conflicts, exact verification results, and unresolved approvals or risks.
