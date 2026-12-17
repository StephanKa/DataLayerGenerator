#!/usr/bin/env python3
"""Check a declared architecture against CMake and C++ include dependencies."""

from __future__ import annotations

import argparse
import ctypes
import fnmatch
import hashlib
import json
import os
import re
import shlex
import sys
from pathlib import Path, PurePosixPath


class ArchitectureError(ValueError):
    """Invalid architecture input or unavailable dependency evidence."""


INCLUDE = re.compile(
    r'^\s*#\s*include\s*(?:([<"])([^>"]+)[>"]\s*(?:(?://.*)|(?:/\*.*?\*/))?|(.*))$',
    re.MULTILINE,
)
ID = re.compile(r'^[a-z][a-z0-9-]*$')


def load_json(path: Path) -> dict:
    """Load a JSON object and reject duplicate keys."""
    def unique(pairs: list[tuple[str, object]]) -> dict:
        result = {}
        for key, value in pairs:
            if key in result:
                raise ArchitectureError(f"duplicate JSON key: {key}")
            result[key] = value
        return result

    try:
        value = json.loads(path.read_text(encoding='utf-8'), object_pairs_hook=unique)
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise ArchitectureError(f"cannot read {path}: {error}") from error
    if not isinstance(value, dict):
        raise ArchitectureError(f"{path} must contain a JSON object")
    return value


def nonempty(value: object, label: str) -> str:
    """Validate and return a non-empty string."""
    if not isinstance(value, str) or not value.strip():
        raise ArchitectureError(f"{label} must be a non-empty string")
    return value


def string_list(value: object, label: str, *, nonempty_list: bool = True) -> list[str]:
    """Validate and return a list of unique non-empty strings."""
    if not isinstance(value, list) or (nonempty_list and not value):
        raise ArchitectureError(f"{label} must be {'a non-empty' if nonempty_list else 'an'} array")
    if not all(isinstance(item, str) and item.strip() for item in value):
        raise ArchitectureError(f"{label} must contain non-empty strings")
    if len(set(value)) != len(value):
        raise ArchitectureError(f"{label} must not contain duplicates")
    return value


def validate_pattern(value: str, label: str) -> None:
    """Validate a repository-relative component path pattern."""
    path = PurePosixPath(value)
    if (
        '\\' in value
        or path.is_absolute()
        or '..' in path.parts
        or ':' in value
    ):
        raise ArchitectureError(f"{label} must be a repository-relative POSIX path or glob")


def validate_spec(spec: dict) -> None:
    """Validate the structure and relationships of an architecture specification."""
    reject_extra(spec, {'schema_version', 'components', 'dependencies', 'data_flows', 'policy'}, 'spec')
    if spec.get('schema_version') != 1:
        raise ArchitectureError('architecture spec schema_version must be 1')
    components = spec.get('components')
    if not isinstance(components, list) or not components:
        raise ArchitectureError('components must be a non-empty array')
    component_ids: set[str] = set()
    targets: set[str] = set()
    for index, component in enumerate(components):
        label = f"components[{index}]"
        if not isinstance(component, dict):
            raise ArchitectureError(f"{label} must be an object")
        reject_extra(
            component,
            {'id', 'description', 'paths', 'public_headers', 'cmake_targets', 'external_dependencies'},
            label,
        )
        component_id = nonempty(component.get('id'), f"{label}.id")
        if not ID.fullmatch(component_id) or component_id in component_ids:
            raise ArchitectureError(f"{label}.id must be a unique lowercase identifier")
        component_ids.add(component_id)
        nonempty(component.get('description'), f"{label}.description")
        for field in ('paths', 'public_headers'):
            patterns = string_list(component.get(field, []), f"{label}.{field}", nonempty_list=field == 'paths')
            for pattern in patterns:
                validate_pattern(pattern, f"{label}.{field}")
        external_dependencies = string_list(
            component.get('external_dependencies', []),
            f"{label}.external_dependencies",
            nonempty_list=False,
        )
        for item in external_dependencies:
            if '*' in item and (not item.endswith('*') or item.count('*') != 1):
                raise ArchitectureError(
                    f"{label}.external_dependencies wildcards are supported only as one trailing '*'"
                )
        component_targets = string_list(
            component.get('cmake_targets', []), f"{label}.cmake_targets", nonempty_list=False
        )
        duplicates = targets.intersection(component_targets)
        if duplicates:
            raise ArchitectureError(f"CMake targets assigned to multiple components: {', '.join(sorted(duplicates))}")
        targets.update(component_targets)

    dependencies = spec.get('dependencies', [])
    if not isinstance(dependencies, list):
        raise ArchitectureError('dependencies must be an array')
    seen_edges: set[tuple[str, str, str]] = set()
    for index, edge in enumerate(dependencies):
        label = f"dependencies[{index}]"
        if not isinstance(edge, dict):
            raise ArchitectureError(f"{label} must be an object")
        reject_extra(edge, {'from', 'to', 'via', 'reason'}, label)
        source = nonempty(edge.get('from'), f"{label}.from")
        destination = nonempty(edge.get('to'), f"{label}.to")
        if source not in component_ids or destination not in component_ids:
            raise ArchitectureError(f"{label} references an unknown component")
        if source == destination:
            raise ArchitectureError(f"{label} must not point to the same component")
        via = edge.get('via')
        if via not in ('link', 'include', 'both'):
            raise ArchitectureError(f"{label}.via must be link, include, or both")
        nonempty(edge.get('reason'), f"{label}.reason")
        key = (source, destination, via)
        if key in seen_edges:
            raise ArchitectureError(f"{label} duplicates a dependency")
        seen_edges.add(key)

    flows = spec.get('data_flows', [])
    if not isinstance(flows, list):
        raise ArchitectureError('data_flows must be an array')
    flow_ids: set[str] = set()
    for index, flow in enumerate(flows):
        label = f"data_flows[{index}]"
        if not isinstance(flow, dict):
            raise ArchitectureError(f"{label} must be an object")
        reject_extra(
            flow,
            {'id', 'from', 'to', 'data', 'mode', 'thread_boundary', 'ownership', 'requirements', 'adr'},
            label,
        )
        flow_id = nonempty(flow.get('id'), f"{label}.id")
        if not ID.fullmatch(flow_id) or flow_id in flow_ids:
            raise ArchitectureError(f"{label}.id must be a unique lowercase identifier")
        flow_ids.add(flow_id)
        for field in ('from', 'to'):
            if nonempty(flow.get(field), f"{label}.{field}") not in component_ids:
                raise ArchitectureError(f"{label}.{field} references an unknown component")
        for field in ('data', 'thread_boundary', 'ownership'):
            nonempty(flow.get(field), f"{label}.{field}")
        if flow.get('mode') not in ('sync', 'async', 'queue'):
            raise ArchitectureError(f"{label}.mode must be sync, async, or queue")
        string_list(flow.get('requirements', []), f"{label}.requirements", nonempty_list=False)
        if 'adr' in flow:
            nonempty(flow['adr'], f"{label}.adr")

    policy = spec.get('policy', {})
    if not isinstance(policy, dict):
        raise ArchitectureError('policy must be an object')
    reject_extra(policy, {'unmapped_severity', 'unresolved_include_allowlist'}, 'policy')
    if policy.get('unmapped_severity', 'error') not in ('error', 'warning'):
        raise ArchitectureError('policy.unmapped_severity must be error or warning')
    allowlist = string_list(
        policy.get('unresolved_include_allowlist', []),
        'policy.unresolved_include_allowlist',
        nonempty_list=False,
    )
    for item in allowlist:
        if item.startswith('/') or '\\' in item or '..' in PurePosixPath(item).parts:
            raise ArchitectureError('unresolved include allowlist entries must be safe include names')
        if '*' in item and (not item.endswith('*') or item.count('*') != 1):
            raise ArchitectureError("include allowlist wildcards are supported only as one trailing '*'")


def reject_extra(value: dict, allowed_keys: set[str], label: str) -> None:
    """Reject fields outside the allowed set."""
    extra = set(value) - allowed_keys
    if extra:
        raise ArchitectureError(f"{label} has unknown fields: {', '.join(sorted(extra))}")


def component_for(path: Path, root: Path, components: list[dict]) -> str | None:
    """Find the component owning a repository path, if uniquely mapped."""
    try:
        relative = path.resolve().relative_to(root).as_posix()
    except ValueError:
        return None
    matches = [
        component['id']
        for component in components
        if any(fnmatch.fnmatchcase(relative, pattern) for pattern in component['paths'])
    ]
    if len(matches) > 1:
        raise ArchitectureError(f"file belongs to multiple components: {relative} ({', '.join(matches)})")
    return matches[0] if matches else None


def allowed(spec: dict, source: str, destination: str, channel: str) -> bool:
    """Check whether a dependency is permitted on the given channel."""
    return any(
        edge['from'] == source
        and edge['to'] == destination
        and edge['via'] in (channel, 'both')
        for edge in spec.get('dependencies', [])
    )


def finding(findings: list[dict], severity: str, code: str, message: str, **details: str) -> None:
    """Append a structured architecture finding."""
    findings.append({'severity': severity, 'code': code, 'message': message, **details})


def safe_internal_path(root: Path, base: Path, value: str) -> Path | None:
    """Resolve an existing file only when it remains inside the repository."""
    path = (base / value).resolve()
    try:
        path.relative_to(root)
    except ValueError:
        return None
    return path if path.is_file() else None


def cmake_targets(build_dir: Path) -> tuple[dict[str, dict], dict[str, set[str]]]:
    """Read CMake File API target records and their dependency graph."""
    reply_dir = build_dir / '.cmake' / 'api' / 'v1' / 'reply'
    indexes = sorted(reply_dir.glob('index-*.json'), key=lambda path: (path.stat().st_mtime_ns, path.name))
    if not indexes:
        raise ArchitectureError(
            f"CMake File API codemodel unavailable in {reply_dir}; configure with the codemodel-v2 query first"
        )
    index = load_json(indexes[-1])
    reply = index.get('reply', {})
    codemodel_ref = reply.get('codemodel-v2')
    if not isinstance(codemodel_ref, dict) or not isinstance(codemodel_ref.get('jsonFile'), str):
        raise ArchitectureError('CMake File API reply has no codemodel-v2 response')
    codemodel = load_json(reply_dir / codemodel_ref['jsonFile'])
    configurations = codemodel.get('configurations')
    if not isinstance(configurations, list) or not configurations:
        raise ArchitectureError('CMake File API codemodel has no configurations')
    targets: dict[str, dict] = {}
    dependencies: dict[str, set[str]] = {}
    for configuration in configurations:
        for target_ref in configuration.get('targets', []):
            name, target_id = target_ref.get('name'), target_ref.get('id')
            json_file = target_ref.get('jsonFile')
            if not all(isinstance(value, str) for value in (name, target_id, json_file)):
                raise ArchitectureError('malformed CMake File API target reference')
            target = load_json(reply_dir / json_file)
            targets[target_id] = target
            dependencies.setdefault(name, set())
    id_to_name = {target_id: target.get('name') for target_id, target in targets.items()}
    for target_id, target in targets.items():
        name = target.get('name')
        if not isinstance(name, str):
            raise ArchitectureError(f"malformed CMake target: {target_id}")
        for dependency in target.get('dependencies', []):
            destination = id_to_name.get(dependency.get('id'))
            if destination:
                dependencies[name].add(destination)
    return targets, dependencies


def target_source_paths(target: dict, source_root: Path, build_root: Path) -> list[Path]:
    """Resolve source paths from a CMake target record."""
    paths = target.get('paths', {})
    target_source_root = Path(paths.get('source', source_root))
    target_build_root = Path(paths.get('build', build_root))
    if not target_source_root.is_absolute():
        target_source_root = source_root / target_source_root
    result = []
    for source in target.get('sources', []):
        name = source.get('path')
        if not isinstance(name, str):
            continue
        base = target_build_root if source.get('isGenerated') else target_source_root
        path = (base / name).resolve()
        if path.is_relative_to(source_root):
            result.append(path)
    return result


def check_cmake(root: Path, build_dir: Path, spec: dict, findings: list[dict]) -> set[tuple[str, str]]:
    """Check CMake target ownership and dependencies against the specification."""
    target_records, graph = cmake_targets(build_dir)
    components = spec['components']
    target_owner = {
        target: component['id']
        for component in components
        for target in component.get('cmake_targets', [])
    }
    mapped_targets = set(target_owner)
    for missing in sorted(mapped_targets - set(graph)):
        finding(
            findings,
            'error',
            'missing-target',
            f"declared CMake target '{missing}' is absent from the File API codemodel",
            target=missing,
        )
    component_edges: set[tuple[str, str]] = set()
    for name in sorted(graph):
        target = next(
            (item for item in target_records.values() if item.get('name') == name),
            {},
        )
        source_paths = target_source_paths(target, root, build_dir)
        belongs_to_project = any(path.is_relative_to(root) for path in source_paths)
        if belongs_to_project and name not in mapped_targets:
            finding(
                findings,
                spec.get('policy', {}).get('unmapped_severity', 'error'),
                'unmapped-target',
                f"CMake target '{name}' is not assigned to a component",
                target=name,
            )
        source_component = target_owner.get(name)
        if source_component is None:
            continue
        for dependency in sorted(graph[name]):
            destination_component = target_owner.get(dependency)
            if destination_component is None or destination_component == source_component:
                if destination_component is None and not any(
                    dependency == item or (item.endswith('*') and dependency.startswith(item[:-1]))
                    for item in next(item for item in components if item['id'] == source_component).get(
                        'external_dependencies', []
                    )
                ):
                    finding(
                        findings,
                        'error',
                        'undeclared-external-dependency',
                        f"component '{source_component}' depends on unassigned CMake target '{dependency}' without an external-dependency declaration",
                        target=name,
                        dependency=dependency,
                        evidence='cmake-target-dependency',
                    )
                if destination_component == source_component:
                    continue
                if destination_component is None:
                    continue
            component_edges.add((source_component, destination_component))
            if not allowed(spec, source_component, destination_component, 'link'):
                finding(
                    findings,
                    'error',
                    'undeclared-link',
                    f"component '{source_component}' depends on '{destination_component}' through CMake target '{name}' -> '{dependency}'",
                    source_target=name,
                    target=dependency,
                    evidence='cmake-target-dependency',
                )
    return component_edges


def command_arguments(entry: dict) -> list[str]:
    """Extract compiler arguments from a compilation database entry."""
    if isinstance(entry.get('arguments'), list) and all(isinstance(item, str) for item in entry['arguments']):
        return entry['arguments']
    command = entry.get('command')
    if not isinstance(command, str):
        raise ArchitectureError('compile_commands.json entry needs command or arguments')
    if os.name != 'nt':
        return shlex.split(command)
    count = ctypes.c_int()
    shell32 = ctypes.WinDLL('shell32', use_last_error=True)
    kernel32 = ctypes.WinDLL('kernel32', use_last_error=True)
    command_line_to_argv = shell32.CommandLineToArgvW
    command_line_to_argv.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)]
    command_line_to_argv.restype = ctypes.POINTER(ctypes.c_wchar_p)
    local_free = kernel32.LocalFree
    local_free.argtypes = [ctypes.c_void_p]
    local_free.restype = ctypes.c_void_p
    arguments = command_line_to_argv(command, ctypes.byref(count))
    if not arguments:
        raise ArchitectureError('cannot parse Windows compile command')
    try:
        return [arguments[index] for index in range(count.value)]
    finally:
        local_free(arguments)


def include_directories(entry: dict, root: Path) -> tuple[Path, list[Path], list[Path]]:
    """Resolve working and include directories from a compilation entry."""
    directory = Path(nonempty(entry.get('directory'), 'compile command directory'))
    if not directory.is_absolute():
        directory = root / directory
    directory = directory.resolve()
    args = command_arguments(entry)
    quote_dirs: list[Path] = []
    include_dirs: list[Path] = []
    index = 0
    while index < len(args):
        arg = args[index]
        option: str | None = None
        value: str | None = None
        if arg in ('-I', '-isystem', '-iquote', '/I') and index + 1 < len(args):
            option, value = arg, args[index + 1]
            index += 1
        else:
            for prefix in ('-isystem', '-iquote', '-I', '/I'):
                if arg.startswith(prefix) and len(arg) > len(prefix):
                    option, value = prefix, arg[len(prefix):]
                    break
        if option and value:
            path = Path(value)
            if not path.is_absolute():
                path = directory / path
            if option == '-iquote':
                quote_dirs.append(path.resolve())
            else:
                include_dirs.append(path.resolve())
        index += 1
    return directory, quote_dirs, include_dirs


def include_edges(root: Path, compile_db: Path, spec: dict, findings: list[dict]) -> set[tuple[str, str]]:
    """Check include dependencies using the compilation database."""
    try:
        entries = json.loads(compile_db.read_text(encoding='utf-8'))
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise ArchitectureError(f"cannot read compile_commands.json {compile_db}: {error}") from error
    if not isinstance(entries, list):
        raise ArchitectureError('compile_commands.json must contain an array')
    components = spec['components']
    global_allowlist = spec.get('policy', {}).get('unresolved_include_allowlist', [])
    edges: set[tuple[str, str]] = set()

    for entry_index, entry in enumerate(entries):
        if not isinstance(entry, dict):
            raise ArchitectureError(f"compile_commands.json entry {entry_index} must be an object")
        directory, quote_dirs, include_dirs = include_directories(entry, root)
        source_name = nonempty(entry.get('file'), f"compile command {entry_index}.file")
        source_path = Path(source_name)
        if not source_path.is_absolute():
            source_path = directory / source_path
        source_path = source_path.resolve()
        if not source_path.is_relative_to(root):
            continue
        component = component_for(source_path, root, components)
        if component is None:
            finding(
                findings,
                spec.get('policy', {}).get('unmapped_severity', 'error'),
                'unmapped-source',
                f"compiled source is not assigned to a component: {source_path.relative_to(root).as_posix()}",
                source=source_path.relative_to(root).as_posix(),
            )
            continue

        pending = [source_path]
        scanned_for_source: set[Path] = set()
        while pending:
            current = pending.pop()
            if current in scanned_for_source:
                continue
            scanned_for_source.add(current)
            current_component = component_for(current, root, components) or component
            try:
                content = current.read_text(encoding='utf-8')
            except (OSError, UnicodeError) as error:
                finding(
                    findings,
                    'error',
                    'unreadable-source',
                    f"cannot read source for include scan: {current}: {error}",
                    source=str(current),
                )
                continue
            for include_match in INCLUDE.finditer(content):
                if include_match.group(3) is not None:
                    include = include_match.group(3).strip()
                    allowed_include = any(
                        include == item or (item.endswith('*') and include.startswith(item[:-1]))
                        for item in global_allowlist
                    ) or any(
                        include == item or (item.endswith('*') and include.startswith(item[:-1]))
                        for item in next(item for item in components if item['id'] == current_component).get(
                            'external_dependencies', []
                        )
                    )
                    if not allowed_include:
                        finding(
                            findings,
                            'error',
                            'unresolved-include',
                            f"non-literal include directive in {current.relative_to(root).as_posix()} could not be resolved: {include}",
                            source=current.relative_to(root).as_posix(),
                            include=include or '<empty>',
                            evidence='include-directive',
                        )
                    continue
                is_quoted, include = include_match.group(1) == '"', include_match.group(2)
                candidates = (
                    ([current.parent] + quote_dirs) if is_quoted else []
                ) + include_dirs
                resolved = next(
                    (path for base in candidates if (path := safe_internal_path(root, base, include)) is not None),
                    None,
                )
                if resolved is None:
                    allowed_include = any(
                        include == item or (item.endswith('*') and include.startswith(item[:-1]))
                        for item in global_allowlist
                    ) or any(
                        include == item or (item.endswith('*') and include.startswith(item[:-1]))
                        for item in next(item for item in components if item['id'] == current_component).get(
                            'external_dependencies', []
                        )
                    )
                    if not allowed_include:
                        finding(
                            findings,
                            'error',
                            'unresolved-include',
                            f"include '{include}' from {current.relative_to(root).as_posix()} could not be resolved or allowlisted",
                            source=current.relative_to(root).as_posix(),
                            include=include,
                            evidence='include-directive',
                        )
                    continue
                pending.append(resolved)
                target_component = component_for(resolved, root, components)
                if target_component is None:
                    finding(
                        findings,
                        spec.get('policy', {}).get('unmapped_severity', 'error'),
                        'unmapped-header',
                        f"included project header is not assigned to a component: {resolved.relative_to(root).as_posix()}",
                        source=resolved.relative_to(root).as_posix(),
                    )
                    continue
                if target_component != current_component:
                    edges.add((current_component, target_component))
                    if not allowed(spec, current_component, target_component, 'include'):
                        finding(
                            findings,
                            'error',
                            'undeclared-include',
                            f"component '{current_component}' includes component '{target_component}' header {resolved.relative_to(root).as_posix()}",
                            source=current.relative_to(root).as_posix(),
                            target=resolved.relative_to(root).as_posix(),
                            evidence='include-directive',
                        )
                    public = any(
                        fnmatch.fnmatchcase(resolved.relative_to(root).as_posix(), pattern)
                        for pattern in next(
                            comp for comp in components if comp['id'] == target_component
                        ).get('public_headers', [])
                    )
                    if not public:
                        finding(
                            findings,
                            'error',
                            'private-header-include',
                            f"component '{current_component}' includes non-public header {resolved.relative_to(root).as_posix()} from '{target_component}'",
                            source=current.relative_to(root).as_posix(),
                            target=resolved.relative_to(root).as_posix(),
                            evidence='include-directive',
                        )
    return edges


def check_unmapped_files(root: Path, spec: dict, build_dir: Path, findings: list[dict]) -> None:
    """Report source files not assigned to a component."""
    extensions = {
        '.c', '.cc', '.cpp', '.cxx', '.c++', '.cppm', '.ixx', '.mpp',
        '.h', '.hh', '.hpp', '.hxx', '.h++', '.inl', '.ipp', '.tpp', '.inc',
    }
    for current, directories, filenames in os.walk(root):
        current_path = Path(current)
        directories[:] = sorted(
            name
            for name in directories
            if name not in {'.git', '.venv', 'node_modules'}
            and not (current_path / name).resolve() == build_dir
            and not build_dir.is_relative_to((current_path / name).resolve())
        )
        for filename in sorted(filenames):
            path = current_path / filename
            if path.suffix.lower() not in extensions:
                continue
            if component_for(path, root, spec['components']) is None:
                finding(
                    findings,
                    spec.get('policy', {}).get('unmapped_severity', 'error'),
                    'unmapped-source',
                    f"C++ file is not assigned to a component: {path.relative_to(root).as_posix()}",
                    source=path.relative_to(root).as_posix(),
                )


def detect_cycles(edges: set[tuple[str, str]]) -> list[list[str]]:
    """Find cycles in a directed component dependency graph."""
    graph: dict[str, set[str]] = {}
    for source, target in edges:
        graph.setdefault(source, set()).add(target)
    cycles: list[list[str]] = []
    active: list[str] = []
    complete: set[str] = set()

    def visit(node: str) -> None:
        if node in active:
            cycle = active[active.index(node):] + [node]
            normalized = min(tuple(cycle[index:-1] + cycle[:index] + [cycle[index]]) for index in range(len(cycle) - 1))
            if list(normalized) not in cycles:
                cycles.append(list(normalized))
            return
        if node in complete:
            return
        active.append(node)
        for target in sorted(graph.get(node, set())):
            visit(target)
        active.pop()
        complete.add(node)

    for node in sorted(graph):
        visit(node)
    return sorted(cycles)


def render_spec(spec: dict) -> str:
    """Render the architecture specification as Markdown and Mermaid."""
    lines = ['# Architecture overview', '', 'Generated from the approved JSON architecture spec.', '', '## Components', '']
    for component in spec['components']:
        lines.extend([f"### `{component['id']}`", '', component['description'], ''])
    lines.extend(['## Dependencies', '', '```mermaid', 'flowchart LR'])
    for component in spec['components']:
        lines.append(f'    {component["id"]}["{component["id"]}"]')
    for edge in spec.get('dependencies', []):
        lines.append(f'    {edge["from"]} -->|{edge["via"]}| {edge["to"]}')
    lines.extend(['```', '', '## Data flows', '', '```mermaid', 'flowchart LR'])
    for flow in spec.get('data_flows', []):
        label = ' '.join(flow['data'].split()).replace('"', "'").replace('|', '/')
        lines.append(f'    {flow["from"]} -->|"{label} ({flow["mode"]})"| {flow["to"]}')
    lines.extend(['```', ''])
    return '\n'.join(lines)


def report_markdown(report: dict) -> str:
    """Render an architecture check report as Markdown."""
    lines = [
        '# Architecture check',
        '',
        f"- Spec SHA-256: `{report['spec_sha256']}`",
        f"- Result: **{'pass' if report['passed'] else 'fail'}**",
        '',
        '## Findings',
        '',
        '| Severity | Code | Finding |',
        '| --- | --- | --- |',
    ]
    if report['findings']:
        for item in report['findings']:
            message = item['message'].replace('|', '\\|').replace('\n', ' ')
            lines.append(f"| {item['severity']} | `{item['code']}` | {message} |")
    else:
        lines.append('| none | none | No dependency violations found. |')
    lines.extend(['', 'Data-flow declarations are structurally checked and advisory; they are not compared with code.', ''])
    return '\n'.join(lines)


def evaluate(root: Path, spec_path: Path, build_dir: Path, compile_db: Path) -> dict:
    """Evaluate the specification against build and include dependencies."""
    spec = load_json(spec_path)
    validate_spec(spec)
    findings: list[dict] = []
    check_unmapped_files(root, spec, build_dir, findings)
    cmake_edges = check_cmake(root, build_dir, spec, findings)
    header_edges = include_edges(root, compile_db, spec, findings)
    observed = cmake_edges | header_edges
    for edge in spec.get('dependencies', []):
        source, destination, via = edge['from'], edge['to'], edge['via']
        used = (
            (via in ('link', 'both') and (source, destination) in cmake_edges)
            or (via in ('include', 'both') and (source, destination) in header_edges)
        )
        if not used:
            finding(
                findings,
                'warning',
                'unused-dependency',
                f"declared {via} dependency '{source}' -> '{destination}' was not observed",
                source=source,
                target=destination,
            )
    for cycle in detect_cycles(observed):
        finding(
            findings,
            'error',
            'dependency-cycle',
            'dependency cycle: ' + ' -> '.join(cycle),
            evidence='observed-component-dependencies',
        )
    findings = list({json.dumps(item, sort_keys=True): item for item in findings}.values())
    findings.sort(key=lambda item: (item['severity'], item['code'], item['message']))
    digest = hashlib.sha256(spec_path.read_bytes()).hexdigest()
    return {
        'schema_version': 1,
        'spec_sha256': digest,
        'passed': not any(item['severity'] == 'error' for item in findings),
        'findings': findings,
        'data_flows': spec.get('data_flows', []),
    }


def write_exclusive(path: Path, content: str) -> None:
    """Write a new output file without replacing an existing path."""
    if path.exists() or path.is_symlink():
        raise ArchitectureError(f"output already exists: {path}")
    if not path.parent.is_dir():
        raise ArchitectureError(f"output parent does not exist: {path.parent}")
    with path.open('x', encoding='utf-8', newline='\n') as output:
        output.write(content)


def main() -> int:
    """Run the architecture checker command-line interface."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('spec', type=Path)
    parser.add_argument('--root', type=Path, default=Path.cwd())
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--compile-commands', type=Path)
    parser.add_argument('--json-report', type=Path)
    parser.add_argument('--markdown-report', type=Path)
    parser.add_argument('--render', type=Path, help='write the generated architecture view')
    parser.add_argument('--check-render', type=Path, help='fail if the generated view is stale')
    args = parser.parse_args()
    try:
        root = args.root.resolve(strict=True)
        spec_path = args.spec if args.spec.is_absolute() else root / args.spec
        spec_path = spec_path.resolve(strict=True)
        build_dir = args.build_dir if args.build_dir.is_absolute() else root / args.build_dir
        build_dir = build_dir.resolve(strict=True)
        compile_db = args.compile_commands
        if compile_db is None:
            compile_db = build_dir / 'compile_commands.json'
        elif not compile_db.is_absolute():
            compile_db = root / compile_db
        compile_db = compile_db.resolve(strict=True)
        report_paths = [path for path in (args.json_report, args.markdown_report, args.render) if path]
        resolved_outputs = {path.resolve() for path in report_paths}
        if len(resolved_outputs) != len(report_paths):
            raise ArchitectureError('output paths must be distinct')
        if args.check_render and args.check_render.resolve() in resolved_outputs:
            raise ArchitectureError('check-render path must differ from output paths')
        for path in report_paths:
            if path.exists() or path.is_symlink():
                raise ArchitectureError(f"output already exists: {path}")
            if not path.parent.is_dir():
                raise ArchitectureError(f"output parent does not exist: {path.parent}")
        spec = load_json(spec_path)
        validate_spec(spec)
        if args.check_render:
            expected = render_spec(spec)
            if not args.check_render.is_file() or args.check_render.read_text(encoding='utf-8') != expected:
                raise ArchitectureError(f"generated architecture view is stale: {args.check_render}")
        report = evaluate(root, spec_path, build_dir, compile_db)
        if args.json_report:
            write_exclusive(args.json_report, json.dumps(report, indent=2, ensure_ascii=False) + '\n')
        if args.markdown_report:
            write_exclusive(args.markdown_report, report_markdown(report))
        if args.render:
            write_exclusive(args.render, render_spec(spec))
        print(report_markdown(report))
        return 0 if report['passed'] else 1
    except (ArchitectureError, OSError, RecursionError) as error:
        print(f"architecture check: {error}", file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
