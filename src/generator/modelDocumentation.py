"""Render validated model declarations as a Sphinx-compatible RST reference."""
import argparse
import os
import string


def _text(value):
    """Return one-line reStructuredText-safe plain text."""
    if value is None:
        return 'N/A'
    rendered = str(value).replace('\n', ' ').replace('\r', ' ')
    return ''.join(f'\\{character}' if character in string.punctuation else character for character in rendered)


def _version(value, default='0.0.0'):
    """Format the validator's Version object or use a documented default."""
    if value is None:
        return default
    return str(value)


def _table(headers, rows):
    """Render a list-table with stable column headings."""
    if not rows:
        return 'None defined.\n'

    lines = [
        '.. list-table::',
        '   :header-rows: 1',
        '   :widths: ' + ' '.join(['1'] * len(headers)),
        '',
    ]
    for row in [headers, *rows]:
        for index, cell in enumerate(row):
            prefix = '   * - ' if index == 0 else '     - '
            lines.append(prefix + _text(cell))
    return '\n'.join(lines) + '\n'


def _section(title, headers, rows):
    """Render one titled model section."""
    return f'{title}\n{"-" * len(title)}\n\n{_table(headers, rows)}\n'


def render_model_documentation(model):
    """Render validated generator model data into a complete RST page."""
    groups = model.get('groups', [])
    group_ids = {group['name']: int(group['baseId'], 0) for group in groups}
    lines = [
        'Generated Model Reference',
        '=========================',
        '',
        'This page is generated from the validated model input during the documentation build.',
        '',
    ]

    group_rows = [
        (
            group['name'],
            f"{group_ids[group['name']]:#x} ({group_ids[group['name']]})",
            _version(group.get('version')),
            group['persistence'],
            group.get('maxPayloadBytes'),
            group.get('allowUpgrade', 'false'),
            group.get('description'),
        )
        for group in groups
    ]
    lines.append(_section(
        'Groups',
        ('Name', 'Base ID (hex, decimal)', 'Version', 'Persistence', 'Payload budget (bytes)',
         'Allow upgrade', 'Description'),
        group_rows,
    ))

    datapoint_rows = []
    for datapoint in model.get('data_points', []):
        relative_id = datapoint['id']
        global_id = group_ids[datapoint['group']] + relative_id
        qualified_name = datapoint['name']
        if datapoint.get('namespace'):
            qualified_name = f"{datapoint['namespace']}::{qualified_name}"
        array_size = datapoint.get('arraySize', 0)
        datapoint_rows.append((
            qualified_name,
            f'{global_id:#x} (offset {relative_id})',
            datapoint['group'],
            datapoint['type'],
            f'[{array_size}]' if array_size else 'Scalar',
            datapoint['access'],
            _version(datapoint.get('version')),
            datapoint.get('description'),
        ))
    lines.append(_section(
        'Datapoints',
        ('Name', 'Global ID', 'Group', 'Type', 'Shape', 'Access', 'Version', 'Description'),
        datapoint_rows,
    ))

    struct_rows = []
    for struct in model.get('structs', []):
        fields = ', '.join(f'{parameter.name}: {parameter.value}' for parameter in struct['parameter'])
        struct_rows.append((struct['name'], fields))
    lines.append(_section('Struct Types', ('Name', 'Fields'), struct_rows))

    enum_rows = []
    for enum in model.get('enums', []):
        values = []
        for value in enum.get('values', []):
            if isinstance(value, str):
                values.append(value)
            else:
                values.append(f'{value.name} = {value.value}')
        enum_rows.append((enum['name'], enum['type'], ', '.join(values)))
    lines.append(_section('Enum Types', ('Name', 'Underlying type', 'Values'), enum_rows))

    type_rows = []
    for data_type in model.get('types', []):
        constraints = []
        for field, label in (
            ('min', 'min'),
            ('max', 'max'),
            ('step', 'step'),
            ('minLength', 'min length'),
            ('maxLength', 'max length'),
            ('pattern', 'pattern'),
        ):
            value = data_type.get(field)
            if value is not None:
                constraints.append(f'{label}: {value}')
        allowed_values = data_type.get('allowedValues', [])
        if allowed_values:
            constraints.append(f'allowed: {", ".join(map(str, allowed_values))}')
        type_rows.append((data_type['name'], data_type['type'], '; '.join(constraints)))
    lines.append(_section('Alias Types', ('Name', 'Underlying type', 'Constraints'), type_rows))

    processor_rows = [
        (
            processor['name'],
            processor['function'],
            processor.get('execution', 'manual'),
            ', '.join(processor.get('inputs', [])),
            ', '.join(processor.get('outputs', [])),
        )
        for processor in model.get('processors', [])
    ]
    lines.append(_section(
        'Processors',
        ('Name', 'Application function', 'Execution', 'Inputs', 'Outputs'),
        processor_rows,
    ))
    return '\n'.join(lines)


def write_model_documentation(model, output_path):
    """Write generated RST using UTF-8, creating the parent directory if needed."""
    output_directory = os.path.dirname(os.path.abspath(output_path))
    os.makedirs(output_directory, exist_ok=True)
    with open(output_path, 'w', encoding='utf-8', newline='\n') as output_file:
        output_file.write(render_model_documentation(model))


def main():
    """Validate the configured model and write its generated RST page."""
    parser = argparse.ArgumentParser(description='Generate RST documentation from a data-layer model.')
    parser.add_argument('--model-dir', required=True, help='Directory containing model JSON or YAML files.')
    parser.add_argument('--schema-dir', required=True, help='Directory containing schema.json.')
    parser.add_argument('--output', required=True, help='Destination RST file.')
    arguments = parser.parse_args()

    # Keep the rendering helper dependency-free; the CLI reuses the generator's
    # existing loader and validation so documentation reflects accepted models.
    from generator import load_validated_model

    model = load_validated_model(arguments.model_dir, arguments.schema_dir)
    write_model_documentation(model, arguments.output)


if __name__ == '__main__':
    main()
