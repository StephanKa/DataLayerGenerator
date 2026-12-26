"""Test suite for generator utility functions (create_group_data_point_dict)."""
import sys
import os
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/')))
import generator  # noqa: F401 — ensures src/generator/ is appended to sys.path
import generator.generator as _gen_module  # loads generator.py submodule explicitly
create_group_data_point_dict = _gen_module.create_group_data_point_dict
create_perfect_hash = _gen_module.create_perfect_hash
perfect_hash = _gen_module.perfect_hash
ROOT = Path(__file__).resolve().parents[2]


class TestCreateGroupDataPointDict(unittest.TestCase):
    """Tests for the create_group_data_point_dict utility function."""

    def test_single_datapoint_no_namespace(self):
        """Test single datapoint without namespace uses plain name."""
        dps = [{'name': 'temp', 'group': 'G1', 'namespace': ''}]
        result = create_group_data_point_dict(dps)
        self.assertEqual(result, {'G1': ['temp']})

    def test_single_datapoint_with_namespace(self):
        """Test single datapoint with namespace prepends 'namespace::' prefix."""
        dps = [{'name': 'temp', 'group': 'G1', 'namespace': 'NS'}]
        result = create_group_data_point_dict(dps)
        self.assertEqual(result, {'G1': ['NS::temp']})

    def test_multiple_datapoints_same_group(self):
        """Test multiple datapoints in the same group are all collected under one key."""
        dps = [
            {'name': 'a', 'group': 'G1', 'namespace': ''},
            {'name': 'b', 'group': 'G1', 'namespace': ''}
        ]
        result = create_group_data_point_dict(dps)
        self.assertIn('G1', result)
        self.assertIn('a', result['G1'])
        self.assertIn('b', result['G1'])
        self.assertEqual(len(result['G1']), 2)

    def test_multiple_groups(self):
        """Test datapoints across different groups produce separate keys."""
        dps = [
            {'name': 'a', 'group': 'G1', 'namespace': ''},
            {'name': 'b', 'group': 'G2', 'namespace': ''}
        ]
        result = create_group_data_point_dict(dps)
        self.assertIn('G1', result)
        self.assertIn('G2', result)
        self.assertEqual(result['G1'], ['a'])
        self.assertEqual(result['G2'], ['b'])

    def test_empty_datapoint_list(self):
        """Test that an empty list returns an empty dict."""
        result = create_group_data_point_dict([])
        self.assertEqual(result, {})

    def test_missing_namespace_key_uses_plain_name(self):
        """Test that a datapoint without a 'namespace' key uses the plain name."""
        dps = [{'name': 'temp', 'group': 'G1'}]
        result = create_group_data_point_dict(dps)
        self.assertEqual(result, {'G1': ['temp']})

    def test_empty_namespace_does_not_add_prefix(self):
        """Test that an empty namespace string does not add '::' to the name."""
        dps = [{'name': 'dp', 'group': 'G', 'namespace': ''}]
        result = create_group_data_point_dict(dps)
        self.assertNotIn('::', result['G'][0])

    def test_mixed_namespaced_and_plain_in_same_group(self):
        """Test a mix of namespaced and plain datapoints in the same group."""
        dps = [
            {'name': 'dp1', 'group': 'G', 'namespace': 'NS'},
            {'name': 'dp2', 'group': 'G', 'namespace': ''}
        ]
        result = create_group_data_point_dict(dps)
        self.assertIn('NS::dp1', result['G'])
        self.assertIn('dp2', result['G'])

    def test_multiple_namespaces_same_group(self):
        """Test multiple different namespaces within the same group are all preserved."""
        dps = [
            {'name': 'dp1', 'group': 'G', 'namespace': 'Alpha'},
            {'name': 'dp2', 'group': 'G', 'namespace': 'Beta'}
        ]
        result = create_group_data_point_dict(dps)
        self.assertIn('Alpha::dp1', result['G'])
        self.assertIn('Beta::dp2', result['G'])

    def test_insertion_order_preserved(self):
        """Test that datapoints appear in insertion order within their group."""
        dps = [
            {'name': 'first', 'group': 'G', 'namespace': ''},
            {'name': 'second', 'group': 'G', 'namespace': ''},
            {'name': 'third', 'group': 'G', 'namespace': ''}
        ]
        result = create_group_data_point_dict(dps)
        self.assertEqual(result['G'], ['first', 'second', 'third'])


class TestCreatePerfectHash(unittest.TestCase):
    """Tests for the generated two-level datapoint ID lookup table."""

    def test_current_and_legacy_ids_resolve_to_their_datapoint(self):
        """Test current and legacy IDs map to their owning datapoint index."""
        data_points = [
            {'group': 'G1', 'id': 1, 'renamedFrom': [7]},
            {'group': 'G2', 'id': 2, 'renamedFrom': []},
        ]
        groups = [
            {'name': 'G1', 'baseId': '0x1000'},
            {'name': 'G2', 'baseId': '0x2000'},
        ]

        result = create_perfect_hash(data_points, groups)

        self.assertEqual(result['bucket_count'], 3)
        resolved = {}
        for bucket in result['buckets']:
            for slot_offset in range(bucket['slot_count']):
                slot = result['slots'][bucket['offset'] + slot_offset]
                if slot['occupied']:
                    resolved[slot['id']] = slot['index']
        self.assertEqual(resolved, {0x1001: 0, 0x1007: 0, 0x2002: 1})

    def test_every_entry_is_at_its_hashed_slot(self):
        """Test each populated slot is located by its primary and secondary hash."""
        data_points = [
            {'group': 'G', 'id': identifier, 'renamedFrom': []}
            for identifier in [1, 2, 3, 4, 5, 100, 1000]
        ]
        result = create_perfect_hash(data_points, [{'name': 'G', 'baseId': '0x4000'}])

        for bucket_index, bucket in enumerate(result['buckets']):
            for slot_offset in range(bucket['slot_count']):
                slot = result['slots'][bucket['offset'] + slot_offset]
                if slot['occupied']:
                    self.assertEqual(perfect_hash(slot['id'], 0) % result['bucket_count'], bucket_index)
                    self.assertEqual(perfect_hash(slot['id'], bucket['seed']) % bucket['slot_count'], slot_offset)

    def test_duplicate_absolute_id_raises(self):
        """Test colliding absolute IDs are rejected during table generation."""
        data_points = [
            {'group': 'G1', 'id': 2, 'renamedFrom': []},
            {'group': 'G2', 'id': 1, 'renamedFrom': []},
        ]
        groups = [
            {'name': 'G1', 'baseId': '0x1000'},
            {'name': 'G2', 'baseId': '0x1001'},
        ]

        with self.assertRaises(_gen_module.DatapointException):
            create_perfect_hash(data_points, groups)


class TestGeneratorCli(unittest.TestCase):
    """Exercise output checking and incremental generation through the CLI."""

    def setUp(self):
        """Create an isolated output directory for each CLI test."""
        self.temporary_directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary_directory.cleanup)
        self.output = Path(self.temporary_directory.name) / 'output'

    def run_generator(self, *flags, model_dir=None):
        """Run the generator against the example model and capture its output."""
        return subprocess.run([
            sys.executable, str(ROOT / 'src/generator/generator.py'),
            '--model_dir', str(model_dir or ROOT / 'src/model'),
            '--out_dir', str(self.output),
            '--template_dir', str(ROOT / 'src/template'),
            '--schema_dir', str(ROOT / 'src/generator'),
            *flags,
        ], capture_output=True, text=True)

    def test_validation_and_missing_outputs_do_not_write(self):
        """Validation-only succeeds; check and dry-run report missing outputs without creating them."""
        validation = self.run_generator('--validate-only')
        self.assertEqual(validation.returncode, 0, validation.stderr)
        self.assertTrue(json.loads(validation.stdout)['valid'])
        self.assertFalse(self.output.exists())

        checked = self.run_generator('--check')
        self.assertEqual(checked.returncode, 1, checked.stderr)
        self.assertIn('create generated/include/datalayer.h', checked.stdout.replace('\\', '/'))
        dry_run = self.run_generator('--dry-run')
        self.assertEqual(dry_run.returncode, 0, dry_run.stderr)
        self.assertIn('create generated/include/datalayer.h', dry_run.stdout.replace('\\', '/'))
        self.assertIn('create generated/doc/model-footprint.json', dry_run.stdout.replace('\\', '/'))
        self.assertFalse(self.output.exists())

    def test_incremental_generation_and_check_cover_every_output(self):
        """Unchanged files keep timestamps while missing and modified files are reported and repaired."""
        generated = self.run_generator()
        self.assertEqual(generated.returncode, 0, generated.stderr)
        files = sorted(path for path in self.output.rglob('*') if path.is_file())
        self.assertEqual(len(files), 10)
        expected = {path: path.read_bytes() for path in files}
        for path in files:
            os.utime(path, ns=(1_600_000_000_000_000_000, 1_600_000_000_000_000_000))
        timestamps = {path: path.stat().st_mtime_ns for path in files}

        unchanged = self.run_generator()
        self.assertEqual(unchanged.returncode, 0, unchanged.stderr)
        self.assertEqual({path: path.stat().st_mtime_ns for path in files}, timestamps)
        self.assertEqual(self.run_generator('--check').returncode, 0)

        changed_option = self.run_generator('--dry-run', '--module_name', 'different_module')
        self.assertEqual(changed_option.returncode, 0, changed_option.stderr)
        self.assertIn('update generated/datalayer_example/pythonBinding.cpp', changed_option.stdout.replace('\\', '/'))
        self.assertEqual({path: path.stat().st_mtime_ns for path in files}, timestamps)
        self.assertEqual(self.run_generator('--check', '--module_name', 'different_module').returncode, 1)

        modified = self.output / 'generated/include/datalayer.h'
        missing = self.output / 'generated/doc/overview.plantuml'
        modified.write_bytes(b'outdated')
        missing.unlink()
        before = {path: (path.read_bytes(), path.stat().st_mtime_ns) for path in files if path.exists()}
        checked = self.run_generator('--check')
        self.assertEqual(checked.returncode, 1, checked.stderr)
        dry_run = self.run_generator('--dry-run')
        self.assertEqual(dry_run.returncode, 0, dry_run.stderr)
        report = dry_run.stdout.replace('\\', '/')
        self.assertIn('update generated/include/datalayer.h', report)
        self.assertIn('create generated/doc/overview.plantuml', report)
        self.assertIn('unchanged generated/include/formatter.h', report)
        self.assertFalse(missing.exists())
        self.assertEqual({path: (path.read_bytes(), path.stat().st_mtime_ns) for path in before}, before)

        repaired = self.run_generator()
        self.assertEqual(repaired.returncode, 0, repaired.stderr)
        self.assertEqual({path: path.read_bytes() for path in files}, expected)
        for path in files:
            if path not in (modified, missing):
                self.assertEqual(path.stat().st_mtime_ns, timestamps[path])
        self.assertEqual(self.run_generator('--check').returncode, 0)

        unrelated = self.output / 'generated/custom.txt'
        unrelated.write_bytes(b'user data')
        self.assertEqual(self.run_generator('--check').returncode, 0)
        self.assertEqual(self.run_generator().returncode, 0)
        self.assertEqual(unrelated.read_bytes(), b'user data')

        for path in files:
            path.write_bytes(b'outdated')
        checked = self.run_generator('--check')
        self.assertEqual(checked.returncode, 1, checked.stderr)
        reported = checked.stdout.replace('\\', '/').splitlines()
        self.assertEqual(len(reported), len(files))
        for path in files:
            self.assertIn(f'update {path.relative_to(self.output).as_posix()}', reported)

    def test_invalid_model_does_not_write_in_dry_run(self):
        """Invalid input fails before any output directory is created."""
        model = Path(self.temporary_directory.name) / 'invalid'
        model.mkdir()
        (model / 'groups.json').write_text('{"Groups": "invalid"}', encoding='utf-8')
        result = self.run_generator('--dry-run', model_dir=model)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('jsonschema', result.stderr)
        self.assertFalse(self.output.exists())

    def test_read_only_modes_do_not_create_python_bytecode(self):
        """Check, dry-run, and validation do not leave bytecode beside generator modules."""
        generator = Path(self.temporary_directory.name) / 'generator'
        shutil.copytree(ROOT / 'src/generator', generator, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
        before = {path.relative_to(generator) for path in generator.rglob('*')}
        for flag, returncode in (('--dry-run', 0), ('--check', 1), ('--validate-only', 0)):
            result = subprocess.run([
                sys.executable, str(generator / 'generator.py'),
                '--model_dir', str(ROOT / 'src/model'),
                '--out_dir', str(self.output),
                '--template_dir', str(ROOT / 'src/template'),
                '--schema_dir', str(generator),
                flag,
            ], capture_output=True, text=True)
            self.assertEqual(result.returncode, returncode, result.stderr)
            self.assertEqual({path.relative_to(generator) for path in generator.rglob('*')}, before)
            self.assertFalse(self.output.exists())


if __name__ == '__main__':
    unittest.main()
