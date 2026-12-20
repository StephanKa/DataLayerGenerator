"""Tests for generated model documentation rendering."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/generator')))
from modelDocumentation import render_model_documentation, write_model_documentation
from validators import Parameter, Version


class TestModelDocumentation(unittest.TestCase):
    """Verify model declarations are represented in the generated RST page."""

    def test_renders_datapoint_contract_and_named_types(self):
        """Include group IDs, access, arrays, and struct/enum/alias details."""
        model = {
            'groups': [{
                'name': 'Main', 'baseId': '0x4000', 'version': Version('1.2.3'),
                'persistence': 'Cyclic', 'maxPayloadBytes': 128, 'allowUpgrade': 'true',
                'description': 'Main group',
            }],
            'data_points': [{
                'name': 'temperature', 'namespace': 'Sensors', 'group': 'Main', 'id': 3,
                'type': 'Reading', 'access': 'READ_ONLY', 'arraySize': 4,
                'version': Version('2.0.0'), 'description': 'Measured temperature',
            }],
            'structs': [{
                'name': 'Reading', 'parameter': [Parameter({'value': 'float'})],
            }],
            'enums': [{
                'name': 'State', 'type': 'uint8_t',
                'values': [Parameter({'Ready': 2}), 'Idle'],
            }],
            'types': [{
                'name': 'Percent', 'type': 'uint8_t', 'min': 0, 'max': 100, 'step': 5,
                'minLength': None, 'maxLength': None, 'pattern': None, 'allowedValues': [0, 25, 100],
            }],
            'processors': [{
                'name': 'Update', 'function': 'update', 'execution': 'on_change',
                'inputs': ['Sensors::temperature'], 'outputs': ['command'],
            }],
        }

        output = render_model_documentation(model)

        for expected in (
            'Generated Model Reference',
            'Main',
            r'0x4000 \(16384\)',
            'true',
            r'0x4003 \(offset 3\)',
            r'Sensors\:\:temperature',
            r'READ\_ONLY',
            'Reading',
            r'value\: float',
            r'Ready \= 2',
            'Percent',
            r'allowed\: 0\, 25\, 100',
            r'on\_change',
        ):
            self.assertIn(expected, output)

    def test_empty_model_sections_are_valid_rst_and_descriptions_are_escaped(self):
        """Render empty sections and prevent inline markup in model prose."""
        output = render_model_documentation({
            'groups': [{
                'name': 'Main', 'baseId': '0x4000', 'version': Version('1.0.0'),
                'persistence': 'None', 'description': None, 'maxPayloadBytes': None,
            }],
            'data_points': [{
                'name': 'value', 'group': 'Main', 'id': 1, 'type': 'int32_t',
                'access': 'READ_WRITE', 'description': '*not markup*',
            }],
        })

        self.assertIn('None defined.', output)
        self.assertIn(r'\*not markup\*', output)
        self.assertIn(r'READ\_WRITE', output)

    def test_writes_utf8_document_to_requested_path(self):
        """Create output parent directories and persist the rendered document."""
        with tempfile.TemporaryDirectory() as temporary_directory:
            output_path = os.path.join(temporary_directory, 'generated', 'model.rst')
            write_model_documentation({'groups': []}, output_path)

            with open(output_path, encoding='utf-8') as output_file:
                output = output_file.read()

        self.assertTrue(output.startswith('Generated Model Reference\n'))


if __name__ == '__main__':
    unittest.main()
