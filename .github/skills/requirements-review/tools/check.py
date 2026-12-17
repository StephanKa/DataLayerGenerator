#!/usr/bin/env python3
"""Check local requirements-review records without changing files."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path


START = '<!-- requirements-review-record'
END = 'requirements-review-record -->'
STAGES = ('drafting', 'architecture', 'testability', 'decision', 'complete')
REVIEW_STATUSES = ('not_started', 'pass', 'changes_requested', 'blocked')
HASH = re.compile(r'sha256:[0-9a-f]{64}\Z')


class CheckError(ValueError):
    """A record, path, or Git check could not be validated."""


def git(root: Path, *args: str) -> subprocess.CompletedProcess[str]:
    """Run Git with the specified repository root and arguments."""
    try:
        return subprocess.run(
            ['git', '-C', str(root), *args],
            text=True,
            capture_output=True,
            check=False,
        )
    except OSError as error:
        raise CheckError(f"cannot run git: {error}") from error


def repository_root(path: Path) -> Path:
    """Resolve the Git repository containing a path."""
    result = git(path, 'rev-parse', '--show-toplevel')
    if result.returncode:
        raise CheckError(f"cannot find Git repository: {result.stderr.strip()}")
    return Path(result.stdout.strip()).resolve()


def inside(root: Path, value: str, label: str) -> Path:
    """Resolve and validate a repository-relative path."""
    if not isinstance(value, str) or not value.strip():
        raise CheckError(f"{label} must be a non-empty repository-relative path")
    path = Path(value)
    if path.is_absolute() or '..' in path.parts or path.drive:
        raise CheckError(f"{label} must be a repository-relative path without '..'")
    try:
        target = (root / path).resolve()
    except (OSError, RuntimeError, ValueError) as error:
        raise CheckError(f"cannot resolve {label}: {error}") from error
    if not target.is_relative_to(root) or target == root:
        raise CheckError(f"{label} must stay inside the repository")
    return target


def check_location(root: Path, value: str) -> Path:
    """Validate the location of an ignored workflow record."""
    target = inside(root, value, 'workflow record')
    relative = target.relative_to(root)
    if len(relative.parts) != 3 or relative.parts[0] != 'workflow-runs' or relative.name != 'workflow.md':
        raise CheckError('workflow record must be workflow-runs/<feature>/workflow.md')
    tracked = git(root, 'ls-files', '--', str(relative.parent))
    if tracked.returncode:
        raise CheckError(f"cannot inspect tracked files: {tracked.stderr.strip()}")
    if tracked.stdout.strip():
        raise CheckError('workflow folder contains tracked files; local-only storage is required')
    ignored = git(root, 'check-ignore', '--no-index', '-q', '--', str(relative))
    if ignored.returncode == 1:
        raise CheckError('workflow record is not Git-ignored; obtain approval before changing ignore rules')
    if ignored.returncode:
        raise CheckError(f"cannot check Git ignore rules: {ignored.stderr.strip()}")
    return target


def fingerprint(root: Path, value: str) -> str:
    """Compute the SHA-256 fingerprint of a requirements file."""
    path = inside(root, value, 'requirements path')
    if not path.is_file():
        raise CheckError(f"requirements file does not exist: {value}")
    try:
        return 'sha256:' + hashlib.sha256(path.read_bytes()).hexdigest()
    except OSError as error:
        raise CheckError(f"cannot read requirements file: {error}") from error


def read_record(path: Path) -> dict:
    """Read and parse a requirements-review record."""
    try:
        text = path.read_text(encoding='utf-8')
    except (OSError, UnicodeError) as error:
        raise CheckError(f"cannot read workflow record: {error}") from error
    if text.count(START) != 1 or text.count(END) != 1 or text.index(START) > text.index(END):
        raise CheckError('workflow record must contain exactly one requirements-review-record block')
    block = text.split(START, 1)[1].split(END, 1)[0].strip()
    try:
        value = json.loads(block, object_pairs_hook=unique_object)
    except (ValueError, json.JSONDecodeError) as error:
        raise CheckError(f"invalid record JSON: {error}") from error
    if not isinstance(value, dict):
        raise CheckError('record JSON must be an object')
    return value


def unique_object(pairs: list[tuple[str, object]]) -> dict:
    """Build a JSON object while rejecting duplicate keys."""
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate key: {key}")
        result[key] = value
    return result


def object_fields(value: object, fields: set[str], label: str) -> dict:
    """Validate an object's required and allowed fields."""
    if not isinstance(value, dict):
        raise CheckError(f"{label} must be an object")
    missing, extra = fields - value.keys(), value.keys() - fields
    if missing or extra:
        raise CheckError(f"{label} has missing fields {sorted(missing)} and unknown fields {sorted(extra)}")
    return value


def text(value: object, label: str, *, empty: bool = False) -> str:
    """Validate a text field and reject template placeholders."""
    if not isinstance(value, str) or (not empty and not value.strip()):
        raise CheckError(f"{label} must be {'a' if not empty else 'a possibly empty'} string")
    if value.startswith('Replace with '):
        raise CheckError(f"{label} contains a template placeholder")
    return value


def strings(value: object, label: str, *, required: bool = False) -> list:
    """Validate a list of text fields."""
    if not isinstance(value, list) or (required and not value):
        raise CheckError(f"{label} must be {'a non-empty' if required else 'an'} array")
    for item in value:
        text(item, label + ' item')
    return value


def items(value: object, label: str, *, require_ids: bool = True) -> list:
    """Validate workflow items and their requirement references."""
    if not isinstance(value, list):
        raise CheckError(f"{label} must be an array")
    for index, item in enumerate(value):
        name = f"{label}[{index}]"
        obj = object_fields(item, {'detail', 'requirement_ids', 'status'}, name)
        text(obj['detail'], name + '.detail')
        strings(obj['requirement_ids'], name + '.requirement_ids', required=require_ids)
        if obj['status'] not in ('open', 'resolved'):
            raise CheckError(f"{name}.status must be open or resolved")
    return value


def validate(root: Path, record: dict) -> None:
    """Validate a requirements-review record and its current gate."""
    record = object_fields(record, {
        'version', 'feature', 'scope', 'inputs', 'stage', 'requirements',
        'questions', 'architecture', 'testability', 'decision', 'next_action',
    }, 'record')
    if type(record['version']) is not int or record['version'] != 1:
        raise CheckError('version must be 1')
    text(record['feature'], 'feature')
    text(record['scope'], 'scope')
    strings(record['inputs'], 'inputs', required=True)
    stage = record['stage']
    if stage not in STAGES:
        raise CheckError(f"stage must be one of {', '.join(STAGES)}")
    next_action = object_fields(record['next_action'], {'owner', 'action'}, 'next_action')
    text(next_action['owner'], 'next_action.owner')
    text(next_action['action'], 'next_action.action')
    req = object_fields(record['requirements'], {'path', 'ids', 'status'}, 'requirements')
    if req['status'] not in ('drafting', 'ready'):
        raise CheckError('requirements.status must be drafting or ready')
    strings(req['ids'], 'requirements.ids', required=req['status'] == 'ready')
    current_hash = fingerprint(root, req['path'])
    questions = items(record['questions'], 'questions', require_ids=False)
    if stage != 'drafting' and (req['status'] != 'ready' or any(q['status'] == 'open' for q in questions)):
        raise CheckError('reviews require ready requirements and no open questions')

    reviews = []
    for name in ('architecture', 'testability'):
        review = object_fields(record[name], {'status', 'reviewed_revision', 'summary', 'findings'}, name)
        if review['status'] not in REVIEW_STATUSES:
            raise CheckError(f"{name}.status must be one of {', '.join(REVIEW_STATUSES)}")
        revision = text(review['reviewed_revision'], name + '.reviewed_revision', empty=True)
        summary = text(review['summary'], name + '.summary', empty=True)
        findings = items(review['findings'], name + '.findings')
        if review['status'] == 'not_started':
            if revision or summary or findings:
                raise CheckError(f"{name} has evidence despite not_started status")
        else:
            if not HASH.fullmatch(revision) or revision != current_hash:
                raise CheckError(f"{name} revision does not match the requirements file")
            if not summary.strip():
                raise CheckError(f"{name}.summary is required for a review")
            if review['status'] in ('changes_requested', 'blocked') and not findings:
                raise CheckError(f"{name} requires findings for changes_requested or blocked")
            if review['status'] == 'pass' and any(item['status'] == 'open' for item in findings):
                raise CheckError(f"{name} cannot pass with open findings")
        reviews.append(review)

    arch, tester = reviews
    if stage in ('drafting', 'architecture') and tester['status'] != 'not_started':
        raise CheckError('testability review cannot start before the architecture gate')
    if stage == 'drafting' and arch['status'] == 'pass':
        raise CheckError('architecture pass must be cleared when returning to drafting')
    if stage in ('testability', 'decision', 'complete') and arch['status'] != 'pass':
        raise CheckError('architecture review must pass before testability review')
    if stage in ('decision', 'complete') and tester['status'] != 'pass':
        raise CheckError('testability review must pass before user decision')
    decision = object_fields(record['decision'], {'status', 'reviewed_revision', 'evidence'}, 'decision')
    if decision['status'] not in ('pending', 'changes_requested', 'approved'):
        raise CheckError('decision.status must be pending, changes_requested, or approved')
    decision_revision = text(decision['reviewed_revision'], 'decision.reviewed_revision', empty=True)
    evidence = text(decision['evidence'], 'decision.evidence', empty=True)
    if decision['status'] == 'pending':
        if decision_revision or evidence:
            raise CheckError('pending decision cannot contain approval evidence')
    else:
        if stage not in ('decision', 'complete'):
            raise CheckError('user decision cannot precede both reviews')
        if decision_revision != current_hash or not HASH.fullmatch(decision_revision) or not evidence.strip():
            raise CheckError('user decision requires evidence and the current requirements revision')
    if (stage == 'complete') != (decision['status'] == 'approved'):
        raise CheckError('complete stage requires approval, and approval requires complete stage')


def main() -> int:
    """Run the requirements-review checker command-line interface."""
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    for name, help_text in (
        ('check-location', 'check an ignored workflow record location before creating it'),
        ('fingerprint', 'print the SHA-256 of a requirements file'),
        ('validate', 'validate a workflow record and its current gate'),
    ):
        command = sub.add_parser(name, help=help_text)
        command.add_argument('path', help='repository-relative path')
    args = parser.parse_args()
    try:
        root = repository_root(Path.cwd())
        if args.command == 'check-location':
            check_location(root, args.path)
            print('Workflow location is ignored and contains no tracked files.')
        elif args.command == 'fingerprint':
            print(fingerprint(root, args.path))
        else:
            path = check_location(root, args.path)
            validate(root, read_record(path))
            print('Workflow record and current gate are valid.')
    except CheckError as error:
        print(f"requirements-review: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
