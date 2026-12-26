"""Tests for the local Flask model editor API."""
import json
import io
import os
import re
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/')))
from generator.model_editor import MAX_ARCHIVE_BYTES, create_app
from generator.generator import DatapointException, load_validated_model, read_model_files
from generator.migrate_model import migrate_model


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
        self.assertTrue(data['metadata']['analysis']['compatibility']['compatible'])
        self.assertEqual(data['metadata']['analysis']['compatibility']['breakingChanges'], [])

    def test_analysis_reports_breaking_changes_and_save_resets_baseline(self):
        """Report edits against the saved model, then reset the comparison after Save."""
        model = valid_model()
        model['Datapoints'][0]['type'] = 'uint32_t'

        response = self.client.post('/api/analyze', json={'model': model})
        compatibility = response.get_json()['metadata']['analysis']['compatibility']

        self.assertEqual(response.status_code, 200)
        self.assertFalse(compatibility['compatible'])
        self.assertEqual(compatibility['breakingChanges'][0]['kind'], 'datapointTypeChanged')

        saved = self.client.put('/api/model', json={'model': model})
        saved_compatibility = saved.get_json()['metadata']['analysis']['compatibility']
        self.assertEqual(saved.status_code, 200)
        self.assertTrue(saved_compatibility['compatible'])
        self.assertEqual(saved_compatibility['breakingChanges'], [])

    def test_editor_shows_saved_model_compatibility_changes(self):
        """Expose compatibility changes in the editor analysis panel."""
        response = self.client.get('/')
        self.assertEqual(response.status_code, 200)
        self.assertIn(b'Compatibility changes since save', response.data)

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
            with open(os.path.join(output_directory, 'generated', 'doc', 'model.rst'), encoding='utf-8') as file:
                documentation = file.read()
            self.assertIn('temperature', documentation)
            self.assertIn(r'READ\_WRITE', documentation)
        fingerprint = re.search(r'inline constexpr uint64_t fingerprint\{ 0x[0-9a-f]{16}ULL \};', generated_header)
        self.assertIsNotNone(fingerprint)
        self.assertIn(fingerprint.group(0), response.get_json()['header'])

    def test_invalid_model_is_not_written(self):
        """Saving an invalid model reports the error without modifying source files."""
        model = valid_model()
        model['Datapoints'][0].pop('type')
        response = self.client.put('/api/model', json={'model': model})
        self.assertEqual(response.status_code, 400)
        with open(os.path.join(self.model_directory, 'datapoints.json'), encoding='utf-8') as file:
            self.assertEqual(json.load(file)['Datapoints'][0]['version'], '1.0.0')

    def test_missing_datapoint_version_uses_documented_default(self):
        """A missing datapoint version validates and generates as 0.0.0."""
        model = valid_model()
        model['Datapoints'][0].pop('version')
        validation = self.client.post('/api/validate', json={'model': model})
        self.assertTrue(validation.get_json()['valid'], validation.get_json())
        preview = self.client.post('/api/preview', json={'model': model})
        self.assertEqual(preview.status_code, 200, preview.get_json())
        response = self.client.put('/api/model', json={'model': model})
        self.assertEqual(response.status_code, 200, response.get_json())
        loaded = load_validated_model(
            self.model_directory,
            os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/generator')),
        )
        self.assertEqual(str(loaded['data_points'][0]['version']), '0.0.0')

    def test_group_upgrade_option_is_a_boolean(self):
        """Group persistence upgrade settings are discoverable and type-checked."""
        model = valid_model()
        model['Groups'][0]['allowUpgrade'] = True
        response = self.client.post('/api/validate', json={'model': model})
        self.assertTrue(response.get_json()['valid'], response.get_json())
        model['Groups'][0]['allowUpgrade'] = 'true'
        response = self.client.post('/api/validate', json={'model': model})
        self.assertFalse(response.get_json()['valid'])

    def test_datapoint_schema_rejects_typos_and_invalid_optional_fields(self):
        """Datapoint schema errors are reported before invalid fields reach generation."""
        invalid_fields = (
            {'acess': 'READ_WRITE'},
            {'access': 'ADMIN'},
            {'version': '1.0'},
            {'arraySize': 0},
            {'allowUpgrade': 'true'},
            {'migration': 'not-valid!'},
        )
        for fields in invalid_fields:
            with self.subTest(fields=fields):
                model = valid_model()
                model['Datapoints'][0].update(fields)
                response = self.client.post('/api/validate', json={'model': model})
                self.assertFalse(response.get_json()['valid'])

    def test_schema_checks_later_entries_without_breaking_analysis(self):
        """Missing fields in later entries are reported rather than causing an API error."""
        model = valid_model()
        model['Datapoints'].append({'name': 'incomplete'})
        validation = self.client.post('/api/validate', json={'model': model})
        analysis = self.client.post('/api/analyze', json={'model': model})
        self.assertFalse(validation.get_json()['valid'])
        self.assertEqual(analysis.status_code, 200)
        self.assertFalse(analysis.get_json()['validation']['valid'])
        self.assertIsNone(analysis.get_json()['metadata'])

    def test_schema_checks_all_model_sections(self):
        """Every section validates entries, including entries after the first."""
        initial = {
            'Enums': {'name': 'State', 'type': 'uint8_t', 'values': ['Ready'], 'autoId': True},
            'Structs': {'name': 'Reading', 'parameter': [{'value': 'int32_t'}]},
            'Processors': {'name': 'Process', 'function': 'process', 'inputs': ['a'], 'outputs': ['b']},
            'Types': {'name': 'Alias', 'type': 'uint8_t'},
        }
        for section in ('Enums', 'Groups', 'Structs', 'Datapoints', 'Processors', 'Types'):
            with self.subTest(section=section):
                model = valid_model()
                entries = model.setdefault(section, [])
                if not entries:
                    entries.append(initial[section])
                entries.append({})
                response = self.client.post('/api/validate', json={'model': model})
                self.assertFalse(response.get_json()['valid'])

    def test_schema_accepts_explicit_enum_values(self):
        """All explicit enum mappings remain valid when every entry is checked."""
        model = valid_model()
        model['Enums'] = [{'name': 'State', 'type': 'uint8_t',
                           'values': [{'Ready': 0}, {'Busy': 1}], 'autoId': False}]
        response = self.client.post('/api/validate', json={'model': model})
        self.assertTrue(response.get_json()['valid'], response.get_json())
        model['Enums'][0]['values'][1] = 'Busy'
        response = self.client.post('/api/validate', json={'model': model})
        self.assertFalse(response.get_json()['valid'])

    def test_valid_model_is_written_to_canonical_files(self):
        """Saving a valid model persists its sections as formatted JSON files."""
        model = valid_model()
        model['Datapoints'][0] = dict(reversed(list(model['Datapoints'][0].items())))
        model['Datapoints'].append({'name': 'pressure', 'group': 'Main', 'id': 1, 'type': 'int32_t',
                                    'access': 'READ_ONLY', 'version': '1.0.0'})
        response = self.client.put('/api/model', json={'model': model})
        self.assertEqual(response.status_code, 200)
        with open(os.path.join(self.model_directory, 'datapoints.json'), encoding='utf-8') as file:
            datapoints = json.load(file)['Datapoints']
        self.assertEqual(len(datapoints), 2)
        self.assertEqual(list(datapoints[0]), ['name', 'group', 'id', 'type', 'access', 'version'])

    def test_rejects_layouts_that_would_duplicate_model_sections(self):
        """YAML and custom JSON inputs are not safe beside canonical JSON output."""
        with open(os.path.join(self.model_directory, 'legacy.yml'), 'w', encoding='utf-8') as file:
            file.write('Groups: []\n')
        schema_directory = os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/generator'))
        with self.assertRaisesRegex(ValueError, 'canonical JSON files only'):
            create_app(self.model_directory, schema_directory)

    def test_archive_roundtrip_does_not_write_until_save(self):
        """Exported models round-trip through import without writing the directory."""
        model = valid_model()
        model['SchemaVersion'] = 1
        model['Datapoints'][0]['name'] = 'changed'
        exported = self.client.post('/api/export', json={'model': model})
        self.assertEqual(exported.status_code, 200)
        with zipfile.ZipFile(io.BytesIO(exported.data)) as archive:
            self.assertEqual(json.loads(archive.read('model.json')), {'SchemaVersion': 1})
            self.assertIn('processors.json', archive.namelist())
        imported = self.client.post('/api/import', data={'file': (io.BytesIO(exported.data), 'model.zip')})
        self.assertEqual(imported.status_code, 200)
        self.assertEqual(imported.get_json()['model']['Datapoints'][0]['name'], 'changed')
        with open(os.path.join(self.model_directory, 'datapoints.json'), encoding='utf-8') as file:
            self.assertEqual(json.load(file)['Datapoints'][0]['name'], 'temperature')
        self.assertFalse(os.path.exists(os.path.join(self.model_directory, 'model.json')))

    def test_import_rejects_invalid_and_unsafe_archives(self):
        """Malformed, invalid and noncanonical ZIP content never replaces the model."""
        for contents in (b'not a zip',):
            response = self.client.post('/api/import', data={'file': (io.BytesIO(contents), 'model.zip')})
            self.assertEqual(response.status_code, 400)
        for filename, contents in (
            ('../datapoints.json', '{"Datapoints": []}'),
            ('datapoints.json', '{"Groups": []}'),
            ('model.json', '{"SchemaVersion": 99}'),
        ):
            archive = io.BytesIO()
            with zipfile.ZipFile(archive, 'w') as output:
                output.writestr(filename, contents)
            archive.seek(0)
            response = self.client.post('/api/import', data={'file': (archive, 'model.zip')})
            self.assertEqual(response.status_code, 400)
        with open(os.path.join(self.model_directory, 'datapoints.json'), encoding='utf-8') as file:
            self.assertEqual(json.load(file)['Datapoints'][0]['name'], 'temperature')

    def test_import_rejects_semantic_errors_and_oversized_content(self):
        """Invalid models and compressed payloads above the limit are rejected."""
        model = valid_model()
        model['Datapoints'][0]['group'] = 'Unknown'
        exported = self.client.post('/api/export', json={'model': model})
        response = self.client.post('/api/import', data={'file': (io.BytesIO(exported.data), 'model.zip')})
        self.assertEqual(response.status_code, 400)
        archive = io.BytesIO()
        with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as output:
            output.writestr('datapoints.json', b' ' * (MAX_ARCHIVE_BYTES + 1))
        archive.seek(0)
        response = self.client.post('/api/import', data={'file': (archive, 'model.zip')})
        self.assertEqual(response.status_code, 400)
        self.assertIn('size limit', response.get_json()['error'])

    def test_upload_limit_does_not_limit_other_editor_requests(self):
        """Only ZIP uploads are subject to the 9 MiB request limit."""
        large_text = 'x' * (MAX_ARCHIVE_BYTES + 1024 * 1024 + 1)
        response = self.client.post('/api/import', data={'file': (io.BytesIO(large_text.encode()), 'model.zip')})
        self.assertEqual(response.status_code, 413)
        self.assertIn('size limit', response.get_json()['error'])
        model = valid_model()
        model['Datapoints'][0]['description'] = large_text
        response = self.client.post('/api/validate', json={'model': model})
        self.assertTrue(response.get_json()['valid'])

    def test_save_preserves_legacy_and_writes_versioned_models(self):
        """Saving legacy models stays legacy, while explicit version metadata round-trips."""
        self.assertEqual(self.client.put('/api/model', json={'model': valid_model()}).status_code, 200)
        metadata_path = os.path.join(self.model_directory, 'model.json')
        self.assertFalse(os.path.exists(metadata_path))
        versioned = {**valid_model(), 'SchemaVersion': 1}
        self.assertEqual(self.client.put('/api/model', json={'model': versioned}).status_code, 200)
        with open(metadata_path, encoding='utf-8') as file:
            self.assertEqual(json.load(file), {'SchemaVersion': 1})
        self.assertEqual(self.client.get('/api/model').get_json()['model']['SchemaVersion'], 1)
        self.assertEqual(self.client.put('/api/model', json={'model': valid_model()}).status_code, 200)
        self.assertFalse(os.path.exists(metadata_path))

    def test_legacy_migration_preserves_inputs_and_rejects_overwrite(self):
        """Migration copies JSON and nested YAML while leaving the source untouched."""
        nested = Path(self.model_directory) / 'nested'
        nested.mkdir()
        (nested / 'extra.yaml').write_text('Types: []\n', encoding='utf-8')
        schema = Path(__file__).resolve().parents[2] / 'src' / 'generator'
        with tempfile.TemporaryDirectory() as output:
            target = Path(output) / 'upgraded'
            migrate_model(self.model_directory, target, schema)
            self.assertEqual((target / 'nested' / 'extra.yaml').read_text(encoding='utf-8'), 'Types: []\n')
            self.assertEqual(json.loads((target / 'model.json').read_text(encoding='utf-8')), {'SchemaVersion': 1})
            self.assertFalse((Path(self.model_directory) / 'model.json').exists())
            self.assertEqual(len(load_validated_model(target, schema)['data_points']), 1)
            with self.assertRaisesRegex(ValueError, 'new or empty'):
                migrate_model(self.model_directory, target, schema)

    def test_migration_rejects_global_id_collisions(self):
        """A model that cannot generate a dispatcher is not migrated."""
        groups_path = Path(self.model_directory) / 'groups.json'
        datapoints_path = Path(self.model_directory) / 'datapoints.json'
        model = valid_model()
        model['Groups'].append({'name': 'Other', 'persistence': 'None', 'baseId': '0x3fff', 'version': '1.0.0'})
        model['Datapoints'].append({'name': 'other', 'group': 'Other', 'id': 1, 'type': 'int32_t',
                                    'access': 'READ_WRITE', 'version': '1.0.0'})
        groups_path.write_text(json.dumps({'Groups': model['Groups']}), encoding='utf-8')
        datapoints_path.write_text(json.dumps({'Datapoints': model['Datapoints']}), encoding='utf-8')
        schema = Path(__file__).resolve().parents[2] / 'src' / 'generator'
        with tempfile.TemporaryDirectory() as output:
            target = Path(output) / 'upgraded'
            with self.assertRaisesRegex(DatapointException, 'duplicate absolute datapoint ID'):
                migrate_model(self.model_directory, target, schema)
            self.assertFalse(target.exists())

    def test_unsupported_schema_versions_are_rejected(self):
        """Unsupported or misplaced versions cannot be silently ignored."""
        schema = Path(__file__).resolve().parents[2] / 'src' / 'generator'
        metadata = Path(self.model_directory) / 'model.json'
        metadata.write_text('{"SchemaVersion": 2}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'Unsupported model schema version'):
            load_validated_model(self.model_directory, schema)
        metadata.unlink()
        (Path(self.model_directory) / 'other.json').write_text('{"SchemaVersion": 1}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'must be declared in model.json'):
            load_validated_model(self.model_directory, schema)

    def test_conversion_keeps_version_metadata_in_json(self):
        """Conversion does not create an unsupported YAML schema-version declaration."""
        metadata = Path(self.model_directory) / 'model.json'
        metadata.write_text('{"SchemaVersion": 1}', encoding='utf-8')
        read_model_files(SimpleNamespace(model_dir=self.model_directory, convert=True))
        self.assertFalse((Path(self.model_directory) / 'model.yml').exists())
        self.assertTrue((Path(self.model_directory) / 'groups.yml').exists())

    def test_conversion_cannot_overwrite_version_metadata(self):
        """A YAML file named model cannot replace the JSON version metadata."""
        metadata = Path(self.model_directory) / 'model.json'
        metadata.write_text('{"SchemaVersion": 1}', encoding='utf-8')
        (Path(self.model_directory) / 'model.yml').write_text('Types: []\n', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'overwrite model.json'):
            read_model_files(SimpleNamespace(model_dir=self.model_directory, convert=True))
        self.assertEqual(json.loads(metadata.read_text(encoding='utf-8')), {'SchemaVersion': 1})


if __name__ == '__main__':
    unittest.main()
