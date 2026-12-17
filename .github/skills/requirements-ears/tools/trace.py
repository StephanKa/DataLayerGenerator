#!/usr/bin/env python3
"""Check IDs, fields, hierarchy, optional-feature conditions, and traceability in EARS Markdown."""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path


DEFAULT_ID_PATTERN = r'(?:STK-[A-Z0-9_-]*\d{3}|SYS-[A-Z0-9_-]*\d{3}|SUB-(?:[A-Z0-9_-]+|<[^>]+>)-\d{3})'
HEADING_PATTERN = re.compile(r'^###\s+(`?([A-Z][A-Z0-9_<>\-]+)`?)\s*-\s*(.+?)\s*$', re.MULTILINE)
FIELD_PATTERN = re.compile(r'^\s*-\s*([^:]+):\s*(.*?)\s*$', re.MULTILINE)
FEATURE_ID_PATTERN = re.compile(r'\bFEAT-(?:[A-Za-z0-9_-]+|<[^>]+>)')
TBD_ID_PATTERN = re.compile(r'\bTBD-\d+\b')
PLACEHOLDER_PATTERN = re.compile(r'<[^>]+>')
MARKDOWN_LINK_PATTERN = re.compile(r'\[([^\]]+)\]\(([^)]+)\)')


class FormatError(ValueError):
    """The input is not a recognizable requirements document."""


def _section(text: str, heading: str) -> str:
    match = re.search(
        rf"^## {re.escape(heading)}\s*$\n(.*?)(?=^## |\Z)",
        text,
        flags=re.MULTILINE | re.DOTALL,
    )
    return match.group(1) if match else ''


def _table_rows(text: str) -> list[tuple[int, list[str]]]:
    rows = []
    for line_number, line in enumerate(text.splitlines(), start=1):
        if not line.lstrip().startswith('|'):
            continue
        cells = [cell.strip().strip('`') for cell in line.strip().strip('|').split('|')]
        if cells and all(re.fullmatch(r':?-{3,}:?', cell.replace(' ', '')) for cell in cells):
            continue
        rows.append((line_number, cells))
    return rows


def _visible_cell(cell: str) -> str:
    return re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', cell).strip().strip('`')


def _has_anchor_link(cell: str, identifier: str) -> bool:
    target = identifier.casefold()
    return any(
        label.strip().strip('`') == identifier and destination.casefold() == f"#{target}"
        for label, destination in MARKDOWN_LINK_PATTERN.findall(cell)
    )


def _has_anchor(text: str, identifier: str) -> bool:
    return bool(re.search(
        rf'<a\s+id=["\']{re.escape(identifier.casefold())}["\']\s*></a>',
        text,
        flags=re.IGNORECASE,
    ))


def _condition(statement: str) -> str | None:
    match = re.match(r'^(Where\s+[^,]+),', statement, flags=re.IGNORECASE)
    return match.group(1).casefold() if match else None


def validate(text: str, id_pattern: str = DEFAULT_ID_PATTERN) -> list[dict[str, object]]:
    """Check requirements structure, hierarchy, and traceability."""
    try:
        id_regex = re.compile(id_pattern)
    except re.error as error:
        raise FormatError(f"invalid ID pattern: {error}") from error

    headings = list(HEADING_PATTERN.finditer(text))
    if not headings:
        raise FormatError("no requirements found; expected headings like '### SYS-001 - Title'")
    if not all(re.fullmatch(id_regex, match.group(2)) for match in headings):
        bad_id = next(match.group(2) for match in headings if not re.fullmatch(id_regex, match.group(2)))
        raise FormatError(f"requirement ID does not match --id-pattern: {bad_id}")

    findings: list[dict[str, object]] = []

    def report(line: int, message: str, severity: str = 'error') -> None:
        findings.append({'severity': severity, 'line': line, 'message': message})

    requirements: dict[str, dict[str, object]] = {}
    for index, match in enumerate(headings):
        identifier = match.group(2)
        line = text.count('\n', 0, match.start()) + 1
        next_heading = re.search(r'^## ', text[match.end():], flags=re.MULTILINE)
        end = match.end() + next_heading.start() if next_heading else len(text)
        if index + 1 < len(headings):
            end = min(end, headings[index + 1].start())
        body = text[match.end():end]
        preceding_lines = text[:match.start()].splitlines()
        expected_anchor = f'<a id="{identifier.casefold()}"></a>'
        if not preceding_lines or preceding_lines[-1].strip().casefold() != expected_anchor:
            report(line, f"{identifier} must have the explicit anchor {expected_anchor} immediately before its heading")
        fields: dict[str, str] = {}
        for field_match in FIELD_PATTERN.finditer(body):
            name, value = field_match.groups()
            normalized_name = name.strip().casefold()
            if normalized_name in fields:
                field_line = line + body.count('\n', 0, field_match.start())
                report(field_line, f"{identifier} has duplicate field: {name.strip()}")
            fields[normalized_name] = value.strip()
        if identifier in requirements:
            report(line, f"duplicate requirement ID: {identifier}")
            continue
        requirements[identifier] = {
            'id': identifier, 'line': line, 'body': body,
            'fields': fields, 'title': match.group(3).strip(),
        }

    features: dict[str, dict[str, object]] = {}
    feature_rows = _table_rows(text)
    for line, cells in feature_rows:
        if not cells or not FEATURE_ID_PATTERN.fullmatch(cells[0]):
            continue
        feature_id = cells[0]
        if feature_id in features:
            report(line, f"duplicate feature ID: {feature_id}")
            continue
        if PLACEHOLDER_PATTERN.search(feature_id):
            report(line, f"feature ID contains a placeholder: {feature_id}")
        selection = cells[2].casefold() if len(cells) > 2 else ''
        if selection not in {'mandatory', 'optional'}:
            report(line, f"{feature_id} selection must be Mandatory or Optional")
        features[feature_id] = {
            'name': cells[1] if len(cells) > 1 else '',
            'selection': selection,
            'line': line,
            'parents': [match.group(0) for match in id_regex.finditer(cells[3])] if len(cells) > 3 else [],
        }

    for feature_id, feature in features.items():
        for parent in feature['parents']:
            if parent not in requirements:
                report(int(feature['line']), f"{feature_id} references unknown stakeholder requirement {parent}")
            elif not parent.startswith('STK-'):
                report(int(feature['line']), f"{feature_id} parent must be a stakeholder requirement")

    open_tbd_ids = {
        cells[0]
        for _, cells in _table_rows(_section(text, 'Open Questions'))
        if len(cells) >= 5 and TBD_ID_PATTERN.fullmatch(cells[0]) and cells[4].casefold() == 'open'
    }

    required_fields = {'statement', 'pattern', 'parent', 'feature/option', 'verification', 'status', 'rationale'}
    for identifier, requirement in requirements.items():
        line = int(requirement['line'])
        fields = requirement['fields']
        if PLACEHOLDER_PATTERN.search(str(requirement['title'])):
            report(line, f"{identifier} title contains a placeholder")
        missing = required_fields - fields.keys()
        if identifier.startswith(('SYS-', 'SUB-')) and not fields.get('allocated to'):
            report(line, f"{identifier} requires the 'Allocated to' field")
        if missing:
            report(line, f"{identifier} is missing required fields: {', '.join(sorted(missing))}")
        for field_name, value in fields.items():
            if PLACEHOLDER_PATTERN.search(value):
                report(line, f"{identifier} contains a placeholder in {field_name}")

        statement = fields.get('statement', '')
        pattern = fields.get('pattern', '').casefold()
        if statement and not re.search(r'\bshall\b', statement, flags=re.IGNORECASE):
            report(line, f"{identifier} statement must contain 'shall'")
        prefixes = {
            'event-driven': r'^When\b',
            'state-driven': r'^While\b',
            'unwanted behaviour': r'^If\b.*\bthen\b',
            'optional feature': r'^Where\b',
        }
        expected_prefix = prefixes.get(pattern)
        if expected_prefix and not re.search(expected_prefix, statement, flags=re.IGNORECASE):
            report(line, f"{identifier} statement does not match its {fields.get('pattern')} pattern")
        if pattern and pattern not in {'ubiquitous', 'complex', *prefixes}:
            report(line, f"{identifier} has unknown EARS pattern: {fields.get('pattern')}")

        status = fields.get('status', '').casefold()
        if status not in {'proposed', 'approved', 'deprecated'}:
            report(line, f"{identifier} has an unknown status: {fields.get('status', '(missing)')}")

        parent_value = fields.get('parent', '')
        parent_match = re.search(r'\b[A-Z][A-Z0-9_-]+\b', parent_value)
        parent = parent_match.group(0) if parent_match else None
        if identifier.startswith('STK-'):
            if parent_value.casefold() != 'none':
                report(line, f"{identifier} must have Parent: None")
        elif not parent:
            report(line, f"{identifier} must reference a parent requirement")
        elif parent not in requirements:
            report(line, f"{identifier} references unknown parent {parent}")
        elif identifier.startswith('SYS-') and not parent.startswith('STK-'):
            report(line, f"{identifier} parent must be a stakeholder requirement")
        elif identifier.startswith('SUB-') and not parent.startswith('SYS-'):
            report(line, f"{identifier} parent must be a system requirement")
        requirement['parent'] = parent
        if parent and parent in requirements and not _has_anchor_link(fields.get('parent', ''), parent):
            report(line, f"{identifier} parent must link to {parent}'s in-document anchor")

        referenced_features = FEATURE_ID_PATTERN.findall(fields.get('feature/option', ''))
        for feature_id in referenced_features:
            if feature_id not in features:
                report(line, f"{identifier} references unknown feature {feature_id}")
        if (
            identifier.startswith(('SYS-', 'SUB-'))
            and any(features.get(feature_id, {}).get('selection') == 'optional' for feature_id in referenced_features)
            and pattern != 'optional feature'
        ):
            report(line, f"{identifier} must use the Optional feature pattern for its optional feature")
        for feature_id in referenced_features:
            selection = features.get(feature_id, {}).get('selection')
            stated_optional = bool(re.search(r'\(\s*optional\s*\)', fields.get('feature/option', ''), re.IGNORECASE))
            stated_mandatory = bool(re.search(r'\(\s*mandatory\s*\)', fields.get('feature/option', ''), re.IGNORECASE))
            if selection == 'optional' and stated_mandatory:
                report(line, f"{identifier} marks an optional feature as Mandatory")
            elif selection == 'mandatory' and stated_optional:
                report(line, f"{identifier} marks a mandatory feature as Optional")

        referenced_tbd = set(TBD_ID_PATTERN.findall(str(requirement['body'])))
        if referenced_tbd & open_tbd_ids and status != 'proposed':
            report(line, f"{identifier} references an open TBD and must remain Proposed")

    children: dict[str, set[str]] = {}
    expected_edges: set[tuple[str, str]] = set()
    for identifier, requirement in requirements.items():
        parent = requirement.get('parent')
        if isinstance(parent, str) and parent in requirements:
            children.setdefault(parent, set()).add(identifier)
            expected_edges.add((parent, identifier))
            parent_fields = requirements[parent]['fields']
            parent_condition = _condition(parent_fields.get('statement', ''))
            child_condition = _condition(requirement['fields'].get('statement', ''))
            if parent_condition and child_condition != parent_condition:
                report(int(requirement['line']), f"{identifier} must preserve its parent's optional condition")
    for identifier, requirement in requirements.items():
        if identifier.startswith(('STK-', 'SYS-')) and identifier not in children:
            report(int(requirement['line']), f"{identifier} has no child requirements", 'info')

    trace_match = re.search(
        r'^## Traceability\s*$\n(.*?)(?=^## |\Z)',
        text,
        flags=re.MULTILINE | re.DOTALL,
    )
    if not trace_match:
        raise FormatError("missing '## Traceability' section")
    trace_section = trace_match.group(1)
    trace_line_offset = text.count('\n', 0, trace_match.start(1))
    actual_edges: dict[tuple[str, str], int] = {}
    trace_rows = _table_rows(trace_section)
    matrix_headers = [
        (line, index)
        for index, (line, cells) in enumerate(trace_rows)
        if [cell.casefold() for cell in cells[:3]]
        == ['system requirement', 'subsystem requirements', 'related tests']
    ]
    if len(matrix_headers) != 1:
        report(trace_line_offset + 1, 'Traceability section must contain exactly one system verification matrix')

    for line, cells in trace_rows:
        if len(cells) < 2:
            continue
        parent_cell = _visible_cell(cells[0])
        parent_ids = [match.group(0) for match in re.finditer(id_pattern, parent_cell)]
        if len(parent_ids) != 1:
            continue
        parent = parent_ids[0]
        child_cell = _visible_cell(cells[1])
        child_ids = [match.group(0) for match in re.finditer(id_pattern, child_cell)]
        if not _has_anchor_link(cells[0], parent):
            report(line + trace_line_offset, f"traceability parent {parent} must link to its in-document anchor")
        for child in child_ids:
            if not _has_anchor_link(cells[1], child):
                report(line + trace_line_offset, f"traceability child {child} must link to its in-document anchor")
        actual_edges.update({(parent, child): line + trace_line_offset for child in child_ids})

    if matrix_headers:
        matrix_line, header_index = matrix_headers[0]
        matrix_rows = trace_rows[header_index + 1:]
        seen_systems: set[str] = set()
        expected_systems = {identifier for identifier in requirements if identifier.startswith('SYS-')}
        for line, cells in matrix_rows:
            absolute_line = line + trace_line_offset
            if len(cells) < 3:
                report(absolute_line, 'system verification matrix row must have three columns')
                continue
            system_cell, subsystem_cell, tests_cell = cells[:3]
            system_ids = [match.group(0) for match in re.finditer(
                id_pattern, _visible_cell(system_cell)
            )]
            if len(system_ids) != 1 or not system_ids[0].startswith('SYS-'):
                report(absolute_line, 'system verification matrix row must identify exactly one system requirement')
                continue
            system_id = system_ids[0]
            if system_id in seen_systems:
                report(absolute_line, f"duplicate system verification matrix row: {system_id}")
            seen_systems.add(system_id)
            if system_id not in expected_systems:
                report(absolute_line, f"system verification matrix references unknown system requirement {system_id}")
            if not _has_anchor_link(system_cell, system_id):
                report(absolute_line, f"system verification matrix must link {system_id} to its in-document anchor")
            if not _has_anchor(text, system_id):
                report(absolute_line, f"system verification matrix target anchor is missing for {system_id}")

            subsystem_ids = [match.group(0) for match in re.finditer(
                id_pattern, _visible_cell(subsystem_cell)
            )]
            expected_subsystems = {
                identifier for identifier, requirement in requirements.items()
                if identifier.startswith('SUB-') and requirement.get('parent') == system_id
            }
            if set(subsystem_ids) != expected_subsystems:
                report(
                    absolute_line,
                    f"{system_id} matrix subsystem requirements do not match its parent-child trace",
                )
            for subsystem_id in subsystem_ids:
                if not _has_anchor_link(subsystem_cell, subsystem_id):
                    report(absolute_line, f"system verification matrix must link {subsystem_id} to its in-document anchor")
                if not _has_anchor(text, subsystem_id):
                    report(absolute_line, f"system verification matrix target anchor is missing for {subsystem_id}")

            test_links = MARKDOWN_LINK_PATTERN.findall(tests_cell)
            if not test_links and not re.search(r'\bno related tests\b', tests_cell, re.IGNORECASE):
                report(absolute_line, f"{system_id} must link related tests or state 'No related tests' explicitly")
            if re.search(r'\bno related tests\b', tests_cell, re.IGNORECASE) and not re.search(
                r'\b(analysis|inspection|demonstration)\b', tests_cell, re.IGNORECASE
            ):
                report(absolute_line, f"{system_id} must name the verification method when it has no related tests")
            for _, destination in test_links:
                if destination.startswith('#'):
                    report(absolute_line, f"{system_id} test links must target a test file or test case, not a document anchor")

        missing_systems = expected_systems - seen_systems
        for system_id in sorted(missing_systems):
            report(matrix_line + trace_line_offset, f"system verification matrix is missing {system_id}")

    for parent, child in sorted(expected_edges - actual_edges.keys()):
        report(int(requirements[child]['line']), f"traceability table is missing {parent} -> {child}")
    for parent, child in sorted(actual_edges.keys() - expected_edges):
        report(actual_edges[(parent, child)], f"traceability table contains unknown or incorrect edge {parent} -> {child}")

    return findings


def main() -> int:
    """Run the requirements traceability checker."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('requirements', type=Path)
    parser.add_argument('--id-pattern', default=DEFAULT_ID_PATTERN, help='regular expression for complete requirement IDs')
    parser.add_argument('--json', action='store_true', help='emit machine-readable JSON')
    args = parser.parse_args()
    try:
        text = args.requirements.read_text(encoding='utf-8')
        findings = validate(text, args.id_pattern)
    except (OSError, UnicodeError, FormatError) as error:
        print(f"requirements trace: {error}", file=sys.stderr)
        return 2
    result = {'requirements': str(args.requirements), 'findings': findings}
    if args.json:
        print(json.dumps(result, indent=2))
    elif findings:
        for finding in findings:
            print(f"{str(finding['severity']).upper()}: line {finding['line']}: {finding['message']}")
    else:
        print('Requirements IDs, fields, hierarchy, and traceability are valid.')
    return 1 if any(finding['severity'] == 'error' for finding in findings) else 0


if __name__ == '__main__':
    raise SystemExit(main())
