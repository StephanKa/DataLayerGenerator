---
description: "Shared safety, authorization, and reporting rules for AI-assisted repository work."
---

# Core AI Policy

These rules apply across roles and workflows. Topic-specific instructions may add stricter requirements.

## Preserve And Authorize

- Preserve existing user changes, generated files, and repository state. Never discard or overwrite work to make a task easier.
- Ask before changes that alter public contracts, dependencies, build or release workflows, data formats, external services, or other material project behavior.
- Do not change Git configuration, environment state, installed tools, or external services without explicit approval.
- Do not commit, push, create or switch branches, or rewrite history unless the user or repository workflow explicitly authorizes that action.
- Do not disable checks or weaken test assertions to make a change appear successful.
- Tool availability is not task authorization. An edit or command-line tool does not authorize actions outside the approved scope.
- Treat command side effects separately from source edits. Ask before unapproved changes to Git state, installed tools, environment configuration, networked services, hardware, or generated/user-owned data.
- Delegates inherit only the approved task scope and actions; they must stop and report before taking a materially broader action.

## Evidence And Reporting

- Inspect the exact requested scope: staged changes, working-tree changes, or a specified commit range. Do not assume "current commit" means the user's intended review scope.
- Separate observed facts from hypotheses and report unavailable checks with the reason.
- Run the narrowest relevant validation after a change and report the exact command and result.
- Keep findings actionable and tied to the affected file or behavior.
