"""Tests for model compatibility reporting."""
import os
import json
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/generator')))
import compatibilityReport
from compatibilityReport import create_compatibility_report


def catalog(data_points):
    """Build a minimal metadata catalog for compatibility tests."""
    return {
        'summary': {'datapoints': len(data_points)},
        'groups': [{'name': 'Default', 'baseId': 0x4000, 'persistence': 'None', 'version': '1.0.0'}],
        'datapoints': data_points,
        'structs': [],
        'enums': [],
        'types': [],
    }


def datapoint(name='value', identifier=0x4001, access='READ_WRITE', data_type='int32_t',
              legacy_ids=None, array_size=0, allow_upgrade=False):
    """Build a minimal datapoint metadata record."""
    return {
        'qualifiedName': name, 'globalId': identifier, 'legacyGlobalIds': legacy_ids or [],
        'group': 'Default', 'access': access, 'type': data_type, 'arraySize': array_size,
        'allowUpgrade': allow_upgrade, 'version': '1.0.0',
    }


class TestCompatibilityReport(unittest.TestCase):
    """Verify breaking and compatible model changes are classified."""

    def test_load_metadata_accepts_validated_processor_catalog(self):
        """Loading a validated model supplies only metadata fields to the catalog."""
        validated = {
            'enums': [],
            'types': [],
            'groups': [],
            'structs': [],
            'data_points': [],
            'processors': [{'name': 'Control', 'function': 'control'}],
        }
        with patch.object(compatibilityReport, 'load_validated_model', return_value=validated):
            metadata = compatibilityReport.load_metadata('model', 'schema')

        self.assertEqual(metadata['summary']['datapoints'], 0)

    def test_legacy_id_retains_compatibility_after_id_change(self):
        """Accept an ID change when the previous ID remains a legacy identifier."""
        report = create_compatibility_report(
            catalog([datapoint()]), catalog([datapoint(identifier=0x4002, legacy_ids=[0x4001])]))

        self.assertTrue(report['compatible'])
        self.assertEqual(report['breakingChanges'], [])

    def test_type_and_write_access_changes_are_breaking(self):
        """Classify changed types and removed write access as breaking changes."""
        report = create_compatibility_report(
            catalog([datapoint()]), catalog([datapoint(access='READ_ONLY', data_type='float')]))

        self.assertFalse(report['compatible'])
        self.assertEqual(
            {change['kind'] for change in report['breakingChanges']},
            {'datapointTypeChanged', 'datapointWriteAccessRemoved'},
        )

    def test_array_shape_and_upgrade_permission_changes_are_breaking(self):
        """Classify array-size changes and removed upgrade permission as breaking changes."""
        report = create_compatibility_report(
            catalog([datapoint(array_size=4, allow_upgrade=True)]),
            catalog([datapoint(array_size=8)]))

        self.assertFalse(report['compatible'])
        self.assertEqual(
            {change['kind'] for change in report['breakingChanges']},
            {'datapointArraySizeChanged', 'datapointUpgradePermissionRemoved'},
        )

    def test_group_storage_and_type_definitions_are_checked(self):
        """Classify persistence-mode and public generated type changes as breaking."""
        previous = catalog([datapoint()])
        current = catalog([datapoint()])
        current['groups'][0]['persistence'] = 'Cyclic'
        previous['structs'] = [{'name': 'Reading', 'members': [{'name': 'raw', 'type': 'int32_t'}]}]
        current['structs'] = [{'name': 'Reading', 'members': [{'name': 'raw', 'type': 'int64_t'}]}]
        previous['enums'] = [{'name': 'State', 'type': 'uint8_t', 'autoId': False, 'values': []}]
        current['enums'] = [{'name': 'State', 'type': 'uint16_t', 'autoId': False, 'values': []}]
        previous['types'] = [{'name': 'Bounded', 'type': 'int32_t', 'minimum': 0, 'maximum': 10}]
        current['types'] = [{'name': 'Bounded', 'type': 'int32_t', 'minimum': 0, 'maximum': 5}]

        report = create_compatibility_report(previous, current)

        self.assertFalse(report['compatible'])
        self.assertEqual(
            {change['kind'] for change in report['breakingChanges']},
            {'groupPersistenceChanged', 'structDefinitionChanged', 'enumDefinitionChanged', 'typeDefinitionChanged'},
        )

    def test_removed_group_is_reported_as_breaking(self):
        """Report a removed group without attempting to inspect its missing configuration."""
        previous = catalog([])
        current = catalog([])
        current['groups'] = []

        report = create_compatibility_report(previous, current)

        self.assertFalse(report['compatible'])
        self.assertEqual(report['breakingChanges'], [{'kind': 'groupRemoved', 'group': 'Default'}])

    def test_fail_on_breaking_cli_returns_failure_and_writes_report(self):
        """Return a failing CLI status while still writing a breaking-change report."""
        with tempfile.TemporaryDirectory() as output_dir:
            output_path = os.path.join(output_dir, 'report.json')
            arguments = [
                'compatibilityReport.py', '--previous-model', 'previous', '--current-model', 'current',
                '--schema-dir', 'schema', '--output', output_path, '--fail-on-breaking',
            ]
            with patch.object(sys, 'argv', arguments), patch.object(
                compatibilityReport, 'load_metadata',
                side_effect=[catalog([datapoint()]), catalog([datapoint(array_size=1)])],
            ):
                status = compatibilityReport.main()

            self.assertEqual(status, 1)
            with open(output_path, encoding='utf-8') as report_file:
                report = json.load(report_file)
            self.assertFalse(report['compatible'])


if __name__ == '__main__':
    unittest.main()
