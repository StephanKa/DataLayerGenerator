"""Upgrade a legacy model into a separate directory without changing the source."""
import argparse
import json
import shutil
from pathlib import Path
from types import SimpleNamespace

if __package__:
    from .generator import CURRENT_SCHEMA_VERSION, create_perfect_hash, load_validated_model, read_model_files
else:
    from generator import CURRENT_SCHEMA_VERSION, create_perfect_hash, load_validated_model, read_model_files


def migrate_model(source, destination, schema_dir):
    """Copy a valid unversioned model and add the current schema version."""
    source = Path(source).resolve()
    destination = Path(destination).resolve()
    if not source.is_dir():
        raise ValueError(f'Model directory does not exist: {source}')
    if destination == source or source in destination.parents:
        raise ValueError('The destination must be outside the source model directory.')
    if destination.exists() and (not destination.is_dir() or any(destination.iterdir())):
        raise ValueError('The destination must be a new or empty directory.')
    model = read_model_files(SimpleNamespace(model_dir=source, convert=False))
    if 'SchemaVersion' in model:
        raise ValueError('The model already has a schema version.')
    validated = load_validated_model(source, schema_dir)
    create_perfect_hash(validated['data_points'], validated['groups'])
    inputs = sorted(path for path in source.rglob('*') if path.suffix.lower() in ('.json', '.yaml', '.yml'))
    if any(path.is_symlink() for path in inputs):
        raise ValueError('Model input files must not be symbolic links.')
    metadata_path = source / 'model.json'
    if metadata_path.exists():
        with metadata_path.open(encoding='utf-8') as file:
            metadata = json.load(file)
    else:
        metadata = {}
    metadata['SchemaVersion'] = CURRENT_SCHEMA_VERSION
    destination.mkdir(parents=True, exist_ok=True)
    for path in inputs:
        target = destination / path.relative_to(source)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, target)
    with (destination / 'model.json').open('w', encoding='utf-8', newline='\n') as file:
        json.dump(metadata, file, indent=2)
        file.write('\n')


def main():
    """Parse migration arguments and write the upgraded copy."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--model-dir', required=True, help='Legacy model directory.')
    parser.add_argument('--out-dir', required=True, help='New or empty destination outside the source.')
    parser.add_argument('--schema-dir', default=Path(__file__).parent, help='Directory containing schema.json.')
    arguments = parser.parse_args()
    migrate_model(arguments.model_dir, arguments.out_dir, arguments.schema_dir)


if __name__ == '__main__':
    main()
