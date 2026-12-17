---
description: "Local-harness entry point for previewing a bootstrap update in a consumer repository. Delegates to the bootstrap-update skill; application requires explicit approval."
---

# Update the C++ AI Assistants Bootstrap

Prompt files run only in the VS Code Local harness. The canonical workflow is the [bootstrap-update skill](../skills/bootstrap-update/SKILL.md); in other harnesses, invoke that skill directly.

Read and follow `.github/skills/bootstrap-update/SKILL.md` and `.github/instructions/core-policy.instructions.md` for the open consumer repository. Stop if `bootstrap-manifest.json`, the upstream bootstrap checkout, or the required tags are unavailable; do not substitute a manual tag comparison for the planner and status tools. Present a file-by-file plan and do not write consumer files or the manifest until the user approves all update effects.
