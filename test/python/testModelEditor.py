"""Tests for the local Flask model editor API."""
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/')))
from generator.model_editor import create_app


def valid_model():
    """Return the smallest complete model accepted by the generator."""
    return {
        'Enums': [],
        'Groups': [{'name': 'Main', 'persistence': 'None', 'baseId': '0x4000', 'version': '1.0.0'}],
        'Structs': [],
        'Datapoints': [{'name': 'temperature', 'group': 'Main', 'id': 0, 'type': 'int32_t',
                        'access': 'READ_WRITE', 'version': '1.0.0'}],
        'Types': [],
    }


class TestModelEditor(unittest.TestCase):
    """Exercise model loading, validation, and persistence through Flask."""

    def setUp(self):
        """Create an isolated model directory and test client."""
        self.temporary_directory = tempfile.TemporaryDirectory()
        self.model_directory = self.temporary_directory.name
        for section, value in valid_model().items():
            filename = f'{section.lower()}.json'
            with open(os.path.join(self.model_directory, filename), 'w', encoding='utf-8') as file:
                json.dump({section: value}, file)
        schema_directory = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/generator'))
        self.client = create_app(self.model_directory, schema_directory).test_client()

    def tearDown(self):
        """Remove the temporary model directory."""
        self.temporary_directory.cleanup()

    def test_get_model_returns_editor_metadata(self):
        """The API exposes merged model data and form choices."""
        response = self.client.get('/api/model')
        data = response.get_json()
        self.assertEqual(response.status_code, 200)
        self.assertTrue(data['validation']['valid'])
        self.assertEqual(data['metadata']['groups'], ['Main'])
        self.assertEqual(data['metadata']['nextIds']['Main'], 1)
        self.assertEqual(data['metadata']['analysis']['collisions'], [])

    def test_analysis_reports_collisions_and_payload_budget(self):
        """Analysis reports unsaved relative ID collisions and budget overflow."""
        model = valid_model()
        model['Groups'][0]['maxPayloadBytes'] = 4
        model['Datapoints'].append({'name': 'pressure', 'group': 'Main', 'id': 0, 'type': 'int32_t',
                                    'access': 'READ_ONLY', 'version': '1.0.0'})
        response = self.client.post('/api/analyze', json={'model': model})
        analysis = response.get_json()['metadata']['analysis']
        self.assertEqual(response.status_code, 200)
        self.assertEqual(analysis['collisions'][0]['kind'], 'relative')
        self.assertTrue(analysis['payloadBudgets'][0]['overBudget'])
        self.assertEqual(analysis['references']['groups'][0]['datapoints'], ['temperature', 'pressure'])

    def test_preview_renders_header_without_writing_files(self):
        """Preview returns generated C++ without persisting the submitted model."""
        response = self.client.post('/api/preview', json={'model': valid_model()})
        self.assertEqual(response.status_code, 200)
        self.assertTrue(response.get_json()['valid'])
        self.assertIn('struct GeneratedDispatcher', response.get_json()['header'])
        with tempfile.TemporaryDirectory() as output_directory:
            src = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src'))
            subprocess.run(
                [sys.executable, os.path.join(src, 'generator', 'generator.py'),
                 '--model_dir', self.model_directory, '--out_dir', output_directory,
                 '--template_dir', os.path.join(src, 'template'),
                 '--schema_dir', os.path.join(src, 'generator')],
                check=True, capture_output=True, text=True,
            )
            header_path = os.path.join(output_directory, 'generated', 'include', 'datalayer.h')
            with open(header_path, encoding='utf-8') as header_file:
                generated_header = header_file.read()
        fingerprint = re.search(r'inline constexpr uint64_t fingerprint\{ 0x[0-9a-f]{16}ULL \};', generated_header)
        self.assertIsNotNone(fingerprint)
        self.assertIn(fingerprint.group(0), response.get_json()['header'])

    def test_invalid_model_is_not_written(self):
        """Saving an invalid model reports the error without modifying source files."""
        model = valid_model()
        model['Datapoints'][0].pop('version')
        response = self.client.put('/api/model', json={'model': model})
        self.assertEqual(response.status_code, 400)
        with open(os.path.join(self.model_directory, 'datapoints.json'), encoding='utf-8') as file:
            self.assertEqual(json.load(file)['Datapoints'][0]['version'], '1.0.0')

    def test_valid_model_is_written_to_canonical_files(self):
        """Saving a valid model persists its sections as formatted JSON files."""
        model = valid_model()
        model['Datapoints'].append({'name': 'pressure', 'group': 'Main', 'id': 1, 'type': 'int32_t',
                                    'access': 'READ_ONLY', 'version': '1.0.0'})
        response = self.client.put('/api/model', json={'model': model})
        self.assertEqual(response.status_code, 200)
        with open(os.path.join(self.model_directory, 'datapoints.json'), encoding='utf-8') as file:
            self.assertEqual(len(json.load(file)['Datapoints']), 2)

    def test_rejects_layouts_that_would_duplicate_model_sections(self):
        """YAML and custom JSON inputs are not safe beside canonical JSON output."""
        with open(os.path.join(self.model_directory, 'legacy.yml'), 'w', encoding='utf-8') as file:
            file.write('Groups: []\n')
        schema_directory = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/generator'))
        with self.assertRaisesRegex(ValueError, 'canonical JSON files only'):
            create_app(self.model_directory, schema_directory)


if __name__ == '__main__':
    unittest.main()
