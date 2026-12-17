#!/usr/bin/env python3
"""Validate local implementation-review records without changing files."""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import sys
from pathlib import Path


SHARED_PATH = Path(__file__).resolve().parents[2] / 'requirements-review' / 'tools' / 'check.py'
SPEC = importlib.util.spec_from_file_location('requirements_review_check', SHARED_PATH)
if SPEC is None or SPEC.loader is None:
    raise RuntimeError(f"cannot load requirements-review checker: {SHARED_PATH}")
SHARED = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SHARED)
CheckError = SHARED.CheckError

START = '<!-- implementation-review-record'
END = 'implementation-review-record -->'
STAGES = ('implementing', 'requirements_feedback', 'specialists', 'testability', 'architecture', 'complete')
SPECIALISTS = ('security', 'modernization', 'performance', 'static_analysis', 'concurrency')
STATUSES = ('not_started', 'pass', 'changes_requested', 'blocked', 'skipped')


def read_record(path: Path) -> dict:
    """Read and parse an implementation-review record."""
    try:
        content = path.read_text(encoding='utf-8')
    except (OSError, UnicodeError) as error:
        raise CheckError(f"cannot read workflow record: {error}") from error
    if content.count(START) != 1 or content.count(END) != 1 or content.index(START) > content.index(END):
        raise CheckError('workflow record must contain exactly one implementation-review-record block')
    try:
        value = json.loads(content.split(START, 1)[1].split(END, 1)[0].strip(),
                           object_pairs_hook=SHARED.unique_object)
    except ValueError as error:
        raise CheckError(f"invalid record JSON: {error}") from error
    if not isinstance(value, dict):
        raise CheckError('record JSON must be an object')
    return value


def fingerprint(root: Path, paths: object) -> str:
    """Fingerprint the selected implementation paths against the baseline."""
    paths = SHARED.strings(paths, 'implementation.paths', required=True)
    entries = []
    seen = set()
    head = SHARED.git(root, 'rev-parse', '--verify', 'HEAD')
    if head.returncode:
        raise CheckError(f"cannot inspect baseline HEAD: {head.stderr.strip()}")
    for value in paths:
        path = SHARED.inside(root, value, 'implementation path')
        original = root / value
        if any(part.is_symlink() for part in (original, *original.parents) if part != root):
            raise CheckError(f"implementation path contains a symlink: {value}")
        if path in seen:
            raise CheckError('implementation paths must be unique')
        seen.add(path)
        try:
            if path.is_file():
                digest = hashlib.sha256(path.read_bytes()).hexdigest()
                mode = path.stat().st_mode
            elif path.exists():
                raise CheckError(f"implementation path is not a file: {value}")
            else:
                digest = None
                mode = None
        except OSError as error:
            raise CheckError(f"cannot read implementation path {value}: {error}") from error
        relative = path.relative_to(root).as_posix()
        index = SHARED.git(root, '--literal-pathspecs', 'ls-files', '--stage', '--', relative)
        if index.returncode:
            raise CheckError(f"cannot inspect Git index for {value}: {index.stderr.strip()}")
        entries.append([relative, digest, mode, index.stdout])
    encoded = json.dumps([head.stdout.strip(), sorted(entries)], ensure_ascii=True,
                         separators=(',', ':')).encode('utf-8')
    return 'sha256:' + hashlib.sha256(encoded).hexdigest()


def review(value: object, label: str, revision: str, *, allow_skip: bool) -> dict:
    """Validate a review record and its implementation revision."""
    obj = SHARED.object_fields(value, {'status', 'revision', 'summary', 'findings'}, label)
    status = obj['status']
    if status not in STATUSES or (status == 'skipped' and not allow_skip):
        raise CheckError(f"{label}.status is invalid")
    reviewed = SHARED.text(obj['revision'], label + '.revision', empty=True)
    summary = SHARED.text(obj['summary'], label + '.summary', empty=True)
    findings = obj['findings']
    if not isinstance(findings, list):
        raise CheckError(f"{label}.findings must be an array")
    for index, finding in enumerate(findings):
        name = f"{label}.findings[{index}]"
        item = SHARED.object_fields(finding, {'detail', 'status'}, name)
        SHARED.text(item['detail'], name + '.detail')
        if item['status'] not in ('open', 'resolved'):
            raise CheckError(f"{name}.status must be open or resolved")
    if status == 'not_started':
        if reviewed or summary or findings:
            raise CheckError(f"{label} has evidence despite not_started status")
    else:
        if not revision or reviewed != revision:
            raise CheckError(f"{label} revision does not match the implementation snapshot")
        if not summary.strip():
            raise CheckError(f"{label}.summary requires review evidence or skip rationale")
        if status in ('blocked', 'changes_requested') and not any(f['status'] == 'open' for f in findings):
            raise CheckError(f"{label} requires an open finding")
        if status == 'pass' and any(f['status'] == 'open' for f in findings):
            raise CheckError(f"{label} cannot pass with open findings")
        if status == 'skipped' and findings:
            raise CheckError(f"{label} cannot skip with findings")
    return obj


def feedback_rounds(root: Path, value: object, stage: str, requirements: dict) -> None:
    """Validate requirements-feedback rounds for the current review stage."""
    if not isinstance(value, list):
        raise CheckError('requirements_feedback must be an array')
    open_rounds = []
    review_paths = set()
    for index, entry in enumerate(value):
        label = f"requirements_feedback[{index}]"
        item = SHARED.object_fields(entry, {
            'detail', 'requirement_ids', 'source', 'original_revision',
            'review_record', 'status', 'revised_revision', 'resolution',
        }, label)
        for field in ('detail', 'source'):
            SHARED.text(item[field], f"{label}.{field}")
        SHARED.strings(item['requirement_ids'], label + '.requirement_ids')
        if not isinstance(item['original_revision'], str) or not SHARED.HASH.fullmatch(item['original_revision']):
            raise CheckError(f"{label}.original_revision must be a requirements fingerprint")
        review_path = SHARED.check_location(root, item['review_record'])
        if review_path in review_paths:
            raise CheckError(f"{label}.review_record must be distinct for each round")
        review_paths.add(review_path)
        if index and item['original_revision'] != value[index - 1]['revised_revision']:
            raise CheckError(f"{label}.original_revision must follow the prior round")
        revised = SHARED.text(item['revised_revision'], label + '.revised_revision', empty=True)
        resolution = SHARED.text(item['resolution'], label + '.resolution', empty=True)
        if item['status'] == 'open':
            if revised or resolution:
                raise CheckError(f"{label} cannot contain a resolution while open")
            open_rounds.append(item)
        elif item['status'] == 'resolved':
            if not SHARED.HASH.fullmatch(revised) or not resolution.strip():
                raise CheckError(f"{label} requires a revised fingerprint and resolution")
        else:
            raise CheckError(f"{label}.status must be open or resolved")
    if stage == 'requirements_feedback':
        if not open_rounds:
            raise CheckError('requirements feedback stage requires an open feedback round')
        if len(open_rounds) != 1 or value[-1] is not open_rounds[0]:
            raise CheckError('only the latest feedback round can be open')
        if open_rounds[0]['original_revision'] != requirements['revision']:
            raise CheckError('open feedback must reference the approved requirements revision')
    elif open_rounds:
        raise CheckError('open requirements feedback blocks implementation and review')
    elif value:
        latest = value[-1]
        path = SHARED.check_location(root, latest['review_record'])
        reviewed = SHARED.read_record(path)
        SHARED.validate(root, reviewed)
        if (reviewed['stage'] != 'complete'
                or reviewed['decision']['status'] != 'approved'
                or SHARED.inside(root, reviewed['requirements']['path'], 'requirements path')
                != SHARED.inside(root, requirements['path'], 'requirements path')
                or latest['revised_revision'] != requirements['revision']
                or reviewed['decision']['reviewed_revision'] != requirements['revision']
                or reviewed['decision']['evidence'] != requirements['approval']):
            raise CheckError('latest feedback requires a completed approved review of current requirements')


def validate(root: Path, record: dict) -> None:
    """Validate an implementation-review record and its current gate."""
    fields = {
        'version', 'feature', 'scope', 'inputs', 'stage', 'implementation',
        'checks', 'specialists', 'testability', 'architecture', 'next_action',
    }
    if isinstance(record, dict) and 'requirements_feedback' in record:
        fields.add('requirements_feedback')
    obj = SHARED.object_fields(record, fields, 'record')
    if type(obj['version']) is not int or obj['version'] != 1:
        raise CheckError('version must be 1')
    SHARED.text(obj['feature'], 'feature')
    SHARED.text(obj['scope'], 'scope')
    inputs = SHARED.object_fields(obj['inputs'], {
        'requirements', 'architecture', 'implementation_authorization'
    }, 'inputs')
    SHARED.text(inputs['implementation_authorization'], 'inputs.implementation_authorization')
    stage = obj['stage']
    if stage not in STAGES:
        raise CheckError(f"stage must be one of {', '.join(STAGES)}")
    for name in ('requirements', 'architecture'):
        item = SHARED.object_fields(inputs[name], {'path', 'revision', 'approval'}, 'inputs.' + name)
        SHARED.text(item['approval'], f"inputs.{name}.approval")
        if name == 'requirements' and stage == 'requirements_feedback':
            SHARED.inside(root, item['path'], 'requirements path')
        elif item['revision'] != SHARED.fingerprint(root, item['path']):
            raise CheckError(f"inputs.{name} revision does not match approved file")
    feedback_rounds(root, obj.get('requirements_feedback', []), stage, inputs['requirements'])
    action = SHARED.object_fields(obj['next_action'], {'owner', 'action'}, 'next_action')
    SHARED.text(action['owner'], 'next_action.owner')
    SHARED.text(action['action'], 'next_action.action')
    impl = SHARED.object_fields(obj['implementation'], {'baseline', 'paths', 'revision'}, 'implementation')
    SHARED.text(impl['baseline'], 'implementation.baseline')
    paths = SHARED.strings(impl['paths'], 'implementation.paths')
    revision = SHARED.text(impl['revision'], 'implementation.revision', empty=True)
    if stage in ('implementing', 'requirements_feedback'):
        if revision:
            raise CheckError('implementation revision must be cleared while implementing')
    elif revision != fingerprint(root, paths):
        raise CheckError('implementation revision does not match current files')
    checks = obj['checks']
    if not isinstance(checks, list):
        raise CheckError('checks must be an array')
    for index, check in enumerate(checks):
        name = f"checks[{index}]"
        item = SHARED.object_fields(check, {'command', 'result', 'revision'}, name)
        SHARED.text(item['command'], name + '.command')
        SHARED.text(item['revision'], name + '.revision')
        if item['result'] not in ('passed', 'failed', 'unavailable'):
            raise CheckError(f"{name}.result must be passed, failed, or unavailable")
        if stage not in ('implementing', 'requirements_feedback') and item['revision'] != revision:
            raise CheckError(f"{name} revision does not match the implementation snapshot")
    if stage not in ('implementing', 'requirements_feedback') and (not checks or any(c['result'] != 'passed' for c in checks)):
        raise CheckError('review gates require recorded passing checks')
    specialists = SHARED.object_fields(obj['specialists'], set(SPECIALISTS), 'specialists')
    reviews = [review(specialists[name], 'specialists.' + name, revision, allow_skip=True)
               for name in SPECIALISTS]
    tester = review(obj['testability'], 'testability', revision, allow_skip=False)
    architect = review(obj['architecture'], 'architecture', revision, allow_skip=False)
    if stage in ('implementing', 'requirements_feedback') and any(r['status'] != 'not_started' for r in reviews + [tester, architect]):
        raise CheckError('reviews must be reset while implementing')
    if stage == 'requirements_feedback' and checks:
        raise CheckError('checks must be cleared during requirements feedback')
    if stage in ('implementing', 'requirements_feedback', 'specialists') and tester['status'] != 'not_started':
        raise CheckError('testability review cannot start before specialist gates')
    if stage in ('implementing', 'requirements_feedback', 'specialists', 'testability') and architect['status'] != 'not_started':
        raise CheckError('architecture review cannot start before testability gate')
    if stage in ('testability', 'architecture', 'complete') and any(
        r['status'] not in ('pass', 'skipped') for r in reviews
    ):
        raise CheckError('all specialist reviews must pass or be skipped before testability')
    if stage in ('architecture', 'complete') and tester['status'] != 'pass':
        raise CheckError('testability review must pass before architecture')
    if stage == 'complete' and architect['status'] != 'pass':
        raise CheckError('architecture review must pass before completion')


def main() -> int:
    """Run the implementation-review checker command-line interface."""
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    for name in ('check-location', 'validate'):
        commands.add_parser(name).add_argument('path', help='repository-relative record path')
    commands.add_parser('fingerprint').add_argument('paths', nargs='+', help='repository-relative changed paths')
    args = parser.parse_args()
    try:
        root = SHARED.repository_root(Path.cwd())
        if args.command == 'check-location':
            SHARED.check_location(root, args.path)
            print('Workflow location is ignored and contains no tracked files.')
        elif args.command == 'fingerprint':
            print(fingerprint(root, args.paths))
        else:
            validate(root, read_record(SHARED.check_location(root, args.path)))
            print('Workflow record and current gate are valid.')
    except CheckError as error:
        print(f"implementation-review: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
