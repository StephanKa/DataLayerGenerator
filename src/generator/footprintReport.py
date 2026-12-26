"""Estimate model value payload and generated dispatcher table footprints."""

BASE_TYPE_SIZES = {
    'bool': 1,
    'uint8_t': 1,
    'int8_t': 1,
    'uint16_t': 2,
    'int16_t': 2,
    'uint32_t': 4,
    'int32_t': 4,
    'float': 4,
    'uint64_t': 8,
    'int64_t': 8,
    'double': 8,
}


def create_footprint_report(metadata, perfect_hash):
    """Return target-independent payload estimates and generated hash table dimensions."""
    enums = {item['name']: item['type'] for item in metadata['enums']}
    aliases = {item['name']: item['type'] for item in metadata['types']}
    structs = {item['name']: item['members'] for item in metadata['structs']}

    def size_of(type_name, visited=frozenset()):
        if type_name in BASE_TYPE_SIZES:
            return BASE_TYPE_SIZES[type_name]
        if type_name in visited:
            return None
        if type_name in enums:
            return size_of(enums[type_name], visited | {type_name})
        if type_name in aliases:
            return size_of(aliases[type_name], visited | {type_name})
        if type_name in structs:
            member_sizes = [size_of(member['type'], visited | {type_name}) for member in structs[type_name]]
            if any(size is None for size in member_sizes):
                return None
            return sum(member_sizes)
        return None

    datapoint_sizes = []
    group_sizes = {group['name']: [] for group in metadata['groups']}
    for datapoint in metadata['datapoints']:
        element_size = size_of(datapoint['type'])
        packed_size = element_size * max(1, datapoint['arraySize']) if element_size is not None else None
        datapoint_sizes.append({
            'qualifiedName': datapoint['qualifiedName'],
            'arraySize': datapoint['arraySize'],
            'packedValueBytes': packed_size,
        })
        group_sizes.setdefault(datapoint['group'], []).append(packed_size)

    groups = []
    for name, sizes in group_sizes.items():
        groups.append({
            'name': name,
            'packedValueBytes': None if any(size is None for size in sizes) else sum(sizes),
        })

    all_sizes = [item['packedValueBytes'] for item in datapoint_sizes]
    buckets = perfect_hash['buckets']
    slots = perfect_hash['slots']
    return {
        'formatVersion': 1,
        'summary': {
            'groups': len(metadata['groups']),
            'datapoints': len(metadata['datapoints']),
            'packedValueBytes': None if any(size is None for size in all_sizes) else sum(all_sizes),
            'unknownSizeDatapoints': [item['qualifiedName'] for item in datapoint_sizes if item['packedValueBytes'] is None],
        },
        'groups': groups,
        'datapoints': datapoint_sizes,
        'dispatcher': {
            'identifierCount': sum(1 + len(item['legacyGlobalIds']) for item in metadata['datapoints']),
            'bucketCount': len(buckets),
            'slotCount': len(slots),
            'bucketFieldBytes': len(buckets) * 12,
            'slotFieldBytes': len(slots) * 9,
            'fieldBytesWithoutAlignment': len(buckets) * 12 + len(slots) * 9,
        },
        'estimationNotes': [
            'Packed value bytes sum primitive member widths and omit C++ struct padding and runtime object overhead.',
            'Dispatcher field bytes omit ABI alignment padding; compiler/linker ROM and RAM usage is not measured.',
            'Types without a known fixed width are reported as unknown rather than assigned a guessed size.',
        ],
    }
