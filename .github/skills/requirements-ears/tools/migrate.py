#!/usr/bin/env python3
"""Migrate legacy EARS requirements documents to linked traceability format."""

from __future__ import annotations

import argparse
import difflib
import importlib.util
import json
import os
import re
import sys
import tempfile
from pathlib import Path, PurePosixPath
from urllib.parse import unquote, urlsplit


TRACE_SCRIPT = Path(__file__).with_name('trace.py')
TRACE_SPEC = importlib.util.spec_from_file_location('requirements_trace', TRACE_SCRIPT)
if TRACE_SPEC is None or TRACE_SPEC.loader is None:
    raise RuntimeError(f"unable to load requirements trace checker: {TRACE_SCRIPT}")
TRACE = importlib.util.module_from_spec(TRACE_SPEC)
TRACE_SPEC.loader.exec_module(TRACE)

ID_PATTERN = TRACE.DEFAULT_ID_PATTERN
ID_RE = re.compile(ID_PATTERN)
HEADING_RE = re.compile(TRACE.HEADING_PATTERN)
FIELD_RE = re.compile(TRACE.FIELD_PATTERN)
PLACEHOLDER_RE = re.compile(TRACE.PLACEHOLDER_PATTERN)
TRACE_SECTION_RE = re.compile(
    r'^## Traceability\s*$\n(.*?)(?=^## |\Z)',
    flags=re.MULTILINE | re.DOTALL,
)
TEST_WORD_RE = re.compile(r'\b(?:test|tests|testing)\b', flags=re.IGNORECASE)


class MigrationError(ValueError):
    """The source or mapping cannot be migrated without guessing."""


def _requirement_records(text: str) -> list[dict[str, object]]:
    headings = list(HEADING_RE.finditer(text))
    if not headings:
        raise MigrationError('no requirements found')

    records: list[dict[str, object]] = []
    seen: set[str] = set()
    for index, heading in enumerate(headings):
        identifier = heading.group(2)
        if not re.fullmatch(ID_RE, identifier):
            raise MigrationError(f"unsupported requirement ID: {identifier}")
        if PLACEHOLDER_RE.search(identifier) or PLACEHOLDER_RE.search(heading.group(3)):
            raise MigrationError(f"requirement {identifier} contains a placeholder")
        if identifier in seen:
            raise MigrationError(f"duplicate requirement ID: {identifier}")
        seen.add(identifier)

        end = headings[index + 1].start() if index + 1 < len(headings) else len(text)
        next_section = re.search(r'^## ', text[heading.end():end], flags=re.MULTILINE)
        if next_section:
            end = heading.end() + next_section.start()
        body = text[heading.end():end]
        fields: dict[str, str] = {}
        for field in FIELD_RE.finditer(body):
            fields[field.group(1).strip().casefold()] = field.group(2).strip()
        parent_value = fields.get('parent')
        if parent_value is None:
            raise MigrationError(f"{identifier} is missing its Parent field")
        parent_ids = [match.group(0) for match in ID_RE.finditer(parent_value)]
        if identifier.startswith('STK-'):
            if parent_value.casefold() != 'none':
                raise MigrationError(f"{identifier} must have Parent: None")
            parent = None
        else:
            if len(parent_ids) != 1:
                raise MigrationError(f"{identifier} must have exactly one parent requirement")
            parent = parent_ids[0]
        records.append({
            'id': identifier,
            'heading': heading.group(0).splitlines()[0],
            'parent': parent,
            'fields': fields,
        })

    record_ids = {str(record['id']) for record in records}
    for record in records:
        identifier = str(record['id'])
        parent = record['parent']
        if parent is not None and parent not in record_ids:
            raise MigrationError(f"{identifier} references unknown parent {parent}")
        if identifier.startswith('SYS-') and (parent is None or not parent.startswith('STK-')):
            raise MigrationError(f"{identifier} must have a stakeholder parent")
        if identifier.startswith('SUB-') and (parent is None or not parent.startswith('SYS-')):
            raise MigrationError(f"{identifier} must have a system parent")
    return records


def _legacy_edges(text: str, records: list[dict[str, object]]) -> set[tuple[str, str]]:
    section = TRACE_SECTION_RE.search(text)
    if section is None:
        raise MigrationError("missing '## Traceability' section")
    section_text = section.group(1)
    if re.search(
        r'^\|\s*System Requirement\s*\|\s*Subsystem Requirements\s*\|\s*Related Tests\s*\|',
        section_text,
        flags=re.MULTILINE,
    ):
        raise MigrationError('requirements already contain the new system verification matrix')

    expected = {
        (str(record['parent']), str(record['id']))
        for record in records
        if record['parent'] is not None
    }
    actual: set[tuple[str, str]] = set()
    header_found = False
    for _, cells in TRACE._table_rows(section_text):
        normalized = [cell.casefold() for cell in cells]
        if normalized[:3] == ['parent id', 'child ids', 'coverage or allocation note']:
            if header_found:
                raise MigrationError('legacy traceability table is ambiguous: duplicate headers')
            header_found = True
            continue
        if not header_found or len(cells) < 2:
            continue
        parent_ids = [match.group(0) for match in ID_RE.finditer(cells[0])]
        if len(parent_ids) != 1:
            continue
        child_ids = [match.group(0) for match in ID_RE.finditer(cells[1])]
        actual.update((parent_ids[0], child_id) for child_id in child_ids)
    if not header_found:
        raise MigrationError('missing legacy Parent ID / Child IDs traceability table')
    if expected != actual:
        missing = sorted(expected - actual)
        extra = sorted(actual - expected)
        details = []
        if missing:
            details.append('missing edges: ' + ', '.join(f"{parent} -> {child}" for parent, child in missing))
        if extra:
            details.append('unexpected edges: ' + ', '.join(f"{parent} -> {child}" for parent, child in extra))
        raise MigrationError('legacy traceability table does not match requirement parents (' + '; '.join(details) + ')')
    return expected


def _validate_test_mapping(
    records: list[dict[str, object]],
    mapping: object,
) -> dict[str, list[str]]:
    system_ids = [str(record['id']) for record in records if str(record['id']).startswith('SYS-')]
    if not isinstance(mapping, dict) or any(not isinstance(key, str) for key in mapping):
        raise MigrationError('test mapping must be a JSON object keyed by system requirement ID')
    if set(mapping) != set(system_ids):
        raise MigrationError('test mapping must include every system requirement and no unknown IDs')

    normalized: dict[str, list[str]] = {}
    fields_by_id = {str(record['id']): record['fields'] for record in records}
    for system_id in system_ids:
        targets = mapping[system_id]
        if not isinstance(targets, list) or any(not isinstance(target, str) for target in targets):
            raise MigrationError(f"{system_id} test mapping must be a list of link destinations")
        if any(not target or any(character.isspace() for character in target) for target in targets):
            raise MigrationError(f"{system_id} test links must be non-empty and contain no whitespace")
        if len(set(targets)) != len(targets):
            raise MigrationError(f"{system_id} has duplicate test links")
        if any(target.startswith('#') or any(char in target for char in '<>|()\\') for target in targets):
            raise MigrationError(f"{system_id} test links must target a file or test case")
        verification = str(fields_by_id[system_id].get('verification', ''))
        if not targets and TEST_WORD_RE.search(verification):
            raise MigrationError(f"{system_id} has test verification but no test links")
        normalized[system_id] = targets
    return normalized


def _linkify_references(text: str, requirement_ids: list[str]) -> str:
    output: list[str] = []
    in_fence = False
    for line in text.splitlines():
        if re.match(r'^\s*(`{3,}|~{3,})', line):
            in_fence = not in_fence
            output.append(line)
            continue
        if in_fence or HEADING_RE.match(line) or re.match(r'^\s*<a\s+id=', line):
            output.append(line)
            continue
        for identifier in sorted(requirement_ids, key=len, reverse=True):
            token = re.compile(
                rf"(?<![A-Za-z0-9_<>\-#\[])`?{re.escape(identifier)}`?(?![A-Za-z0-9_<>\-])"
            )
            line = token.sub(f"[{identifier}](#{identifier.casefold()})", line)
        output.append(line)
    trailing_newline = text.endswith('\n')
    return '\n'.join(output) + ('\n' if trailing_newline else '')


def _add_anchors(text: str, records: list[dict[str, object]]) -> str:
    ids_by_heading = {str(record['heading']): str(record['id']) for record in records}
    output: list[str] = []
    for line in text.splitlines():
        identifier = ids_by_heading.get(line)
        if identifier is not None:
            output.append(f'<a id="{identifier.casefold()}"></a>')
        output.append(line)
    trailing_newline = text.endswith('\n')
    return '\n'.join(output) + ('\n' if trailing_newline else '')


def _matrix_text(records: list[dict[str, object]], test_mapping: dict[str, list[str]]) -> str:
    child_ids: dict[str, list[str]] = {}
    system_ids = []
    for record in records:
        identifier = str(record['id'])
        if identifier.startswith('SYS-'):
            system_ids.append(identifier)
        elif identifier.startswith('SUB-'):
            child_ids.setdefault(str(record['parent']), []).append(identifier)

    rows = [
        '| System Requirement | Subsystem Requirements | Related Tests |',
        '| --- | --- | --- |',
    ]
    for system_id in system_ids:
        system_link = f"[{system_id}](#{system_id.casefold()})"
        subsystem_links = ', '.join(
            f"[{child_id}](#{child_id.casefold()})" for child_id in child_ids.get(system_id, [])
        ) or 'None'
        test_links = []
        for target in test_mapping[system_id]:
            parsed = urlsplit(target)
            label = PurePosixPath(parsed.path).name or 'test case'
            test_links.append(f"[{label}]({target})")
        if test_links:
            related_tests = ', '.join(test_links)
        else:
            verification = str(next(
                record['fields']['verification']
                for record in records if record['id'] == system_id
            )).rstrip('.')
            related_tests = f"No related tests; verification by {verification}."
        rows.append(f"| {system_link} | {subsystem_links} | {related_tests} |")
    return '\n'.join(rows)


def migrate_text(text: str, test_mapping: object) -> str:
    """Return a migrated document, refusing formats or mappings that require guessing."""
    records = _requirement_records(text)
    if re.search(r'^\s*<a\s+id=', text, flags=re.MULTILINE):
        raise MigrationError('requirements already contain explicit anchors; refusing to migrate again')
    if re.search(r'^\s*### System Verification Traceability\s*$', text, flags=re.MULTILINE):
        raise MigrationError('requirements already contain a system verification matrix')
    _legacy_edges(text, records)
    normalized_mapping = _validate_test_mapping(records, test_mapping)

    requirement_ids = [str(record['id']) for record in records]
    migrated = _linkify_references(text, requirement_ids)
    migrated = _add_anchors(migrated, records)
    trace_section = TRACE_SECTION_RE.search(migrated)
    if trace_section is None:
        raise MigrationError("missing '## Traceability' section")
    matrix = _matrix_text(records, normalized_mapping)
    insertion = trace_section.end(1)
    separator = '' if migrated[:insertion].endswith('\n\n') else '\n' if migrated[:insertion].endswith('\n') else '\n\n'
    block = separator + '### System Verification Traceability\n\n' + matrix + '\n'
    return migrated[:insertion] + block + migrated[insertion:]


def _load_mapping(path: Path) -> object:
    try:
        raw = path.read_text(encoding='utf-8')
    except (OSError, UnicodeError) as error:
        raise MigrationError(f"cannot read test mapping {path}: {error}") from error

    def reject_duplicate_keys(pairs: list[tuple[str, object]]) -> dict[str, object]:
        result: dict[str, object] = {}
        for key, value in pairs:
            if key in result:
                raise MigrationError(f"duplicate test mapping key: {key}")
            result[key] = value
        return result

    try:
        return json.loads(raw, object_pairs_hook=reject_duplicate_keys)
    except json.JSONDecodeError as error:
        raise MigrationError(f"invalid test mapping JSON: {error}") from error


def _validate_local_targets(source: Path, mapping: dict[str, list[str]]) -> None:
    for system_id, targets in mapping.items():
        for target in targets:
            parsed = urlsplit(target)
            if parsed.scheme:
                if parsed.scheme not in {'http', 'https'} or not parsed.netloc:
                    raise MigrationError(f"{system_id} has an unsupported test link: {target}")
                continue
            if parsed.netloc or parsed.path.startswith('/'):
                raise MigrationError(f"{system_id} test link must be relative or HTTP(S): {target}")
            linked_file = (source.parent / unquote(parsed.path)).resolve()
            if not linked_file.is_file():
                raise MigrationError(f"{system_id} test link target does not exist: {target}")


def _write_in_place(source: Path, original: bytes, migrated: bytes) -> Path:
    if source.is_symlink():
        raise MigrationError('refusing to migrate a symbolic-link source')
    backup = source.with_name(source.name + '.pre-traceability.bak')
    if backup.exists() or backup.is_symlink():
        raise MigrationError(f"backup already exists; refusing to overwrite it: {backup}")

    descriptor, temporary_name = tempfile.mkstemp(prefix=f".{source.name}.", suffix='.tmp', dir=source.parent)
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, 'wb') as stream:
            stream.write(migrated)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temporary, source.stat().st_mode)
        with backup.open('xb') as stream:
            stream.write(original)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(backup, source.stat().st_mode)
        os.replace(temporary, source)
    except OSError:
        if temporary.exists():
            temporary.unlink()
        raise
    return backup


def main() -> int:
    """Run the requirements migration command-line interface."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('requirements', type=Path, help='legacy requirements file to migrate in place')
    parser.add_argument('--tests', type=Path, required=True, help='JSON mapping every SYS ID to test link destinations')
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument('--dry-run', action='store_true', help='print the deterministic diff without writing files')
    action.add_argument('--apply', action='store_true', help='apply the migration and create a source backup')
    args = parser.parse_args()

    try:
        source = args.requirements
        original_bytes = source.read_bytes()
        source_text = original_bytes.decode('utf-8')
        newline = '\r\n' if '\r\n' in source_text else '\n'
        normalized_text = source_text.replace('\r\n', '\n')
        test_mapping = _load_mapping(args.tests)
        records = _requirement_records(normalized_text)
        normalized_mapping = _validate_test_mapping(records, test_mapping)
        _validate_local_targets(source, normalized_mapping)
        migrated_text = migrate_text(normalized_text, normalized_mapping)
        findings = TRACE.validate(migrated_text)
        errors = [finding for finding in findings if finding['severity'] == 'error']
        if errors:
            details = '; '.join(
                f"line {finding['line']}: {finding['message']}" for finding in errors
            )
            raise MigrationError(f"migrated requirements failed validation: {details}")
        migrated_bytes = migrated_text.replace('\n', newline).encode('utf-8')
        if args.dry_run:
            diff = difflib.unified_diff(
                source_text.splitlines(keepends=True),
                migrated_bytes.decode('utf-8').splitlines(keepends=True),
                fromfile=str(source),
                tofile=f"{source} (migrated)",
            )
            sys.stdout.writelines(diff)
            return 0
        backup = _write_in_place(source, original_bytes, migrated_bytes)
    except (OSError, UnicodeError, MigrationError, TRACE.FormatError) as error:
        print(f"requirements migration: {error}", file=sys.stderr)
        return 2
    print(f"Migrated {source}; original preserved at {backup}.")
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
