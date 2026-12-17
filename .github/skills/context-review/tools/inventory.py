#!/usr/bin/env python3
"""List AI context files and flag oversized root guidance or exact repeated passages."""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
from collections import defaultdict
from pathlib import Path

EXCLUDED_DIRS = {'.git', '.idea', '.venv', 'build', 'dist', 'node_modules', 'vendor'}
INLINE_CODE_PATTERN = re.compile(r'`+[^`]*`+')
WORD_PATTERN = re.compile(r"\b[\w'-]+\b", re.UNICODE)
NORMALIZE_PATTERN = re.compile(r'[^\w]+', re.UNICODE)
LIST_PREFIX_PATTERN = re.compile(r'^\s*(?:[-*+]|\d+[.)])\s+')
MARKDOWN_LINK_PATTERN = re.compile(r'!?\[[^\]]*\]\([^)]*\)')


def markdown_without_code(text: str) -> list[str]:
    """Return Markdown lines with fenced code blocks removed."""
    lines: list[str] = []
    fence_character = ''
    fence_length = 0
    for line in text.splitlines():
        fence = re.match(r'^\s*(`{3,}|~{3,})', line)
        if fence:
            marker = fence.group(1)
            if not fence_character:
                fence_character = marker[0]
                fence_length = len(marker)
            elif marker[0] == fence_character and len(marker) >= fence_length:
                fence_character = ''
                fence_length = 0
            lines.append('')
        elif fence_character:
            lines.append('')
        else:
            lines.append(INLINE_CODE_PATTERN.sub('', line))
    return lines


def context_files(root: Path) -> list[Path]:
    """Find eligible context files below the repository root."""
    candidates = []
    markdown_paths = set(root.rglob('*.md')) | set(root.rglob('AGENTS.md.example'))
    for path in markdown_paths:
        relative = path.relative_to(root)
        if EXCLUDED_DIRS.intersection(relative.parts):
            continue
        parts = relative.parts
        if (
            path.name in {'AGENTS.md', 'AGENTS.md.example'}
            or relative.as_posix() == '.github/copilot-instructions.md'
            or (len(parts) == 3 and parts[0] == '.github' and parts[1] in {'agents', 'instructions', 'prompts'})
            or (len(parts) >= 3 and parts[0] == '.github' and parts[1] == 'skills')
            or (len(parts) == 3 and parts[0] == '.ai' and parts[1] == 'agents')
            or (len(parts) >= 2 and parts[0] == 'profiles')
        ):
            candidates.append(path)
    return sorted(candidates)


def _front_matter(text: str) -> dict[str, str]:
    lines = text.splitlines()
    if not lines or lines[0].strip() != '---':
        return {}
    try:
        end = next(index for index, line in enumerate(lines[1:], start=1) if line.strip() == '---')
    except StopIteration:
        return {}
    fields: dict[str, str] = {}
    for line in lines[1:end]:
        match = re.match(r'^([A-Za-z_][A-Za-z0-9_-]*):\s*(.*)$', line)
        if match:
            fields[match.group(1)] = match.group(2).strip().strip("'\"")
    return fields


def _kind_and_scope(relative: str, text: str) -> tuple[str, str]:
    parts = Path(relative).parts
    fields = _front_matter(text)
    if Path(relative).name == 'AGENTS.md':
        return 'AGENTS.md', 'repository-wide' if len(parts) == 1 else f"directory: {Path(*parts[:-1]).as_posix()}"
    if relative == 'AGENTS.md.example':
        return 'AGENTS.md template', 'repository-wide after adoption'
    if relative == '.github/copilot-instructions.md':
        return 'Copilot instructions', 'repository-wide'
    if len(parts) > 1 and parts[0] == '.github' and parts[1] == 'instructions':
        return 'instruction', f"applyTo: {fields['applyTo']}" if fields.get('applyTo') else 'editor default / on demand'
    if len(parts) > 1 and parts[0] == '.github' and parts[1] == 'agents':
        return 'agent adapter', 'agent discovery'
    if len(parts) > 1 and parts[0] == '.github' and parts[1] == 'prompts':
        return 'prompt', 'on demand'
    if len(parts) > 1 and parts[0] == '.github' and parts[1] == 'skills':
        return 'skill', 'on demand'
    if len(parts) > 1 and parts[0] == '.ai' and parts[1] == 'agents':
        return 'detailed agent prompt', 'referenced by agent adapter'
    if parts and parts[0] == 'profiles':
        return 'profile', f"profile: {parts[1]}" if len(parts) > 1 else 'profile'
    return 'context', 'repository-defined'


def _paragraphs(text: str) -> list[tuple[int, str]]:
    visible = markdown_without_code(text)
    paragraphs: list[tuple[int, str]] = []
    current: list[str] = []
    start_line = 1
    in_front_matter = bool(visible and visible[0].strip() == '---')
    for line_number, line in enumerate(visible, start=1):
        if in_front_matter:
            if line_number > 1 and line.strip() == '---':
                in_front_matter = False
            continue
        if not line.strip():
            if current:
                paragraphs.append((start_line, ' '.join(current)))
                current = []
            continue
        if line.lstrip().startswith('|') or line.lstrip().startswith('<!--'):
            continue
        cleaned = re.sub(r'^#{1,6}\s+', '', line.strip())
        cleaned = re.sub(r'^>\s?', '', cleaned)
        is_bullet = bool(LIST_PREFIX_PATTERN.match(cleaned))
        cleaned = LIST_PREFIX_PATTERN.sub('', cleaned)
        if is_bullet:
            if current:
                paragraphs.append((start_line, ' '.join(current)))
                current = []
            paragraphs.append((line_number, cleaned.strip()))
            continue
        if not current:
            start_line = line_number
        current.append(cleaned.strip())
    if current:
        paragraphs.append((start_line, ' '.join(current)))
    return paragraphs


def _is_reference(paragraph: str, min_duplicate_words: int) -> bool:
    """Identify passages that mainly link to canonical guidance."""
    if not MARKDOWN_LINK_PATTERN.search(paragraph):
        return False
    residual = MARKDOWN_LINK_PATTERN.sub(' ', paragraph)
    return len(WORD_PATTERN.findall(residual)) < min_duplicate_words


def inventory(root: Path, *, max_root_lines: int = 150, min_duplicate_words: int = 8) -> dict:
    """Inventory context files and flag repeated or oversized content."""
    entries = []
    duplicates: dict[str, list[dict[str, object]]] = defaultdict(list)
    findings: list[dict[str, str]] = []
    for path in context_files(root):
        relative = path.relative_to(root).as_posix()
        text = path.read_text(encoding='utf-8')
        lines = len(text.splitlines())
        words = len(WORD_PATTERN.findall(text))
        kind, scope = _kind_and_scope(relative, text)
        entries.append({
            'file': relative,
            'kind': kind,
            'scope': scope,
            'lines': lines,
            'words': words,
            'approx_tokens': math.ceil(words * 1.3),
        })
        if relative == 'AGENTS.md' and lines > max_root_lines:
            findings.append({
                'severity': 'warning',
                'file': relative,
                'message': f"root AGENTS.md has {lines} lines; configured target is {max_root_lines}",
            })
        for line_number, paragraph in _paragraphs(text):
            normalized = NORMALIZE_PATTERN.sub(' ', paragraph.casefold()).strip()
            if len(WORD_PATTERN.findall(normalized)) >= min_duplicate_words:
                duplicates[normalized].append({
                    'file': relative,
                    'line': line_number,
                    'reference': _is_reference(paragraph, min_duplicate_words),
                })

    for normalized, locations in sorted(duplicates.items()):
        distinct_files = {location['file'] for location in locations}
        if len(distinct_files) < 2:
            continue
        excerpt = ' '.join(normalized.split()[:16])
        word_count = len(WORD_PATTERN.findall(normalized))
        if all(location['reference'] for location in locations):
            findings.append({
                'severity': 'info',
                'file': ', '.join(sorted(distinct_files)),
                'message': f"repeated reference passage ({word_count} words; links to canonical guidance): {excerpt}",
            })
            continue
        findings.append({
            'severity': 'warning',
            'file': ', '.join(sorted(distinct_files)),
            'message': f"exact repeated passage ({word_count} words): {excerpt}",
        })
    return {'files': entries, 'findings': findings}


def main() -> int:
    """Run the context inventory command-line interface."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', nargs='?', type=Path, default=Path.cwd())
    parser.add_argument('--max-root-lines', type=int, default=150)
    parser.add_argument('--min-duplicate-words', type=int, default=8)
    parser.add_argument('--json', action='store_true', help='emit machine-readable JSON')
    args = parser.parse_args()
    root = args.root.resolve()
    if not root.is_dir():
        parser.error(f"not a directory: {root}")
    if args.max_root_lines < 1 or args.min_duplicate_words < 1:
        parser.error('line and duplicate-word limits must be positive')

    result = inventory(
        root,
        max_root_lines=args.max_root_lines,
        min_duplicate_words=args.min_duplicate_words,
    )
    if args.json:
        print(json.dumps({'root': str(root), **result}, indent=2))
    else:
        for entry in result['files']:
            print(
                f"{entry['file']}: {entry['kind']}; {entry['scope']}; "
                f"{entry['lines']} lines, {entry['words']} words, ~{entry['approx_tokens']} tokens"
            )
        for finding in result['findings']:
            print(f"{finding['severity'].upper()}: {finding['file']}: {finding['message']}")
    return 1 if any(finding['severity'] != 'info' for finding in result['findings']) else 0


if __name__ == '__main__':
    raise SystemExit(main())
