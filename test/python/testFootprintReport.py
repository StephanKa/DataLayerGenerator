"""Tests for target-independent generated model footprint estimates."""
import os
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), '../../src/generator')))
from footprintReport import create_footprint_report


class TestFootprintReport(unittest.TestCase):
    """Verify packed payload estimates and dispatcher table dimensions."""

    def test_sizes_arrays_aliases_structs_and_hash_tables(self):
        """Resolve fixed-width values and report raw hash table fields."""
        metadata = {
            'groups': [{'name': 'Default'}],
            'datapoints': [
                {'qualifiedName': 'scalar', 'group': 'Default', 'type': 'Count', 'arraySize': 0, 'legacyGlobalIds': [1]},
                {'qualifiedName': 'readings', 'group': 'Default', 'type': 'Reading', 'arraySize': 3, 'legacyGlobalIds': []},
            ],
            'enums': [{'name': 'Mode', 'type': 'uint16_t'}],
            'types': [{'name': 'Count', 'type': 'Mode'}],
            'structs': [{'name': 'Reading', 'members': [{'name': 'value', 'type': 'int32_t'}, {'name': 'state', 'type': 'Mode'}]}],
        }

        report = create_footprint_report(metadata, {'buckets': [{}, {}], 'slots': [{}, {}, {}]})

        self.assertEqual(report['summary']['packedValueBytes'], 20)
        self.assertEqual(report['groups'][0]['packedValueBytes'], 20)
        self.assertEqual(report['dispatcher']['identifierCount'], 3)
        self.assertEqual(report['dispatcher']['bucketFieldBytes'], 24)
        self.assertEqual(report['dispatcher']['slotFieldBytes'], 27)

    def test_unknown_type_makes_total_unknown_without_guessing(self):
        """Mark unresolved data sizes as unknown in both group and model totals."""
        metadata = {
            'groups': [{'name': 'Default'}],
            'datapoints': [
                {'qualifiedName': 'view', 'group': 'Default', 'type': 'std::string_view',
                 'arraySize': 0, 'legacyGlobalIds': []},
            ],
            'enums': [],
            'types': [],
            'structs': [],
        }

        report = create_footprint_report(metadata, {'buckets': [], 'slots': []})

        self.assertIsNone(report['summary']['packedValueBytes'])
        self.assertEqual(report['summary']['unknownSizeDatapoints'], ['view'])


if __name__ == '__main__':
    unittest.main()
