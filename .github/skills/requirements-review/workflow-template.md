# Requirements review workflow

The JSON block is the authoritative workflow record. Replace all example values;
keep exactly one block. The validator reads the requirements file as raw bytes.

<!-- requirements-review-record
{
  "version": 1,
  "feature": "Replace with feature name",
  "scope": "Replace with agreed scope",
  "inputs": ["Replace with an authoritative input"],
  "stage": "drafting",
  "requirements": {
    "path": "docs/requirements/modernization.md",
    "ids": [],
    "status": "drafting"
  },
  "questions": [],
  "architecture": {
    "status": "not_started",
    "reviewed_revision": "",
    "summary": "",
    "findings": []
  },
  "testability": {
    "status": "not_started",
    "reviewed_revision": "",
    "summary": "",
    "findings": []
  },
  "decision": {
    "status": "pending",
    "reviewed_revision": "",
    "evidence": ""
  },
  "next_action": {
    "owner": "Requirements Engineer",
    "action": "Draft the requirements"
  }
}
requirements-review-record -->

## Context and handoffs

Record supporting context and detailed handoffs here. Gate fields, findings, and
questions must also be recorded in the JSON block; prose here is not validated.
