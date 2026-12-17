---
name: update-bootstrap
description: "Compatibility alias for the current bootstrap update workflow; use bootstrap-update for new requests."
disable-model-invocation: true
---

# Bootstrap Update Compatibility Alias

## Use And Boundaries

This legacy entry point is retained for existing explicit invocations. The
canonical workflow is [bootstrap-update](../bootstrap-update/SKILL.md). Do not
perform a separate update process from this alias.

## Procedure

1. Open the canonical `bootstrap-update` skill.
2. Follow its preview, approval, merge, and verification requirements.

## Output

Return the canonical workflow's source and target tags, update decisions,
changes, conflicts, and verification results. Do not edit files from this
compatibility alias.
