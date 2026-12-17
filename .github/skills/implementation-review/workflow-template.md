# Implementation review workflow

The JSON block is the authoritative workflow record. Replace example values.

<!-- implementation-review-record
{
  "version": 1,
  "feature": "Replace with feature name",
  "scope": "Replace with approved scope",
  "inputs": {
    "requirements": {"path": "docs/requirements/modernization.md", "revision": "", "approval": "Replace with requirements approval evidence"},
    "architecture": {"path": "docs/architecture.md", "revision": "", "approval": "Replace with architecture approval evidence"},
    "implementation_authorization": "Replace with explicit implementation authorization"
  },
  "stage": "implementing",
  "implementation": {"baseline": "Replace with baseline evidence", "paths": [], "revision": ""},
  "requirements_feedback": [],
  "checks": [],
  "specialists": {
    "security": {"status": "not_started", "revision": "", "summary": "", "findings": []},
    "modernization": {"status": "not_started", "revision": "", "summary": "", "findings": []},
    "performance": {"status": "not_started", "revision": "", "summary": "", "findings": []},
    "static_analysis": {"status": "not_started", "revision": "", "summary": "", "findings": []},
    "concurrency": {"status": "not_started", "revision": "", "summary": "", "findings": []}
  },
  "testability": {"status": "not_started", "revision": "", "summary": "", "findings": []},
  "architecture": {"status": "not_started", "revision": "", "summary": "", "findings": []},
  "next_action": {"owner": "Coder", "action": "Implement the approved scope"}
}
implementation-review-record -->

## Context and handoffs

Keep detailed handoffs and prior review rounds here. Gate fields and findings
must also be recorded in the JSON block; prose here is not validated.

For each requirements feedback round, retain the triggering finding, affected
requirement IDs, source, prior requirements fingerprint, linked requirements
review record, and eventual resolution and new fingerprint in
`requirements_feedback`. Do not delete completed rounds.
