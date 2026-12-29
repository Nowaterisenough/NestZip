"""Turn the staged Qt runtime into individually verified Windows resources."""

import hashlib
import json
import lzma
from pathlib import Path
import sys


def pack(stage: Path, work: Path) -> None:
    manifest = stage / 'update-manifest.json'
    release = json.loads(manifest.read_text(encoding='utf-8'))
    resources = []
    entries = []
    files = release['files'] + [{'path': manifest.name}]
    for number, item in enumerate(files, 201):
        relative = item['path']
        source = stage / relative
        if not source.is_file() or source.is_symlink():
            raise ValueError(f'Missing runtime file: {relative}')
        if any(part in ('', '.', '..') for part in relative.split('/')) or any(
                c in relative for c in '\":\\\r\n'):
            raise ValueError(f'Invalid runtime path: {relative}')
        data = source.read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        if 'sha256' in item and (digest != item['sha256'] or len(data) != item['size']):
            raise ValueError(f'Runtime changed after manifest generation: {relative}')
        blob = work / f'{number}.lzma'
        blob.write_bytes(lzma.compress(data, format=lzma.FORMAT_ALONE, preset=5))
        resources.append(f'{number} RCDATA "{blob.as_posix()}"')
        checksum = ', '.join(f'0x{byte:02x}' for byte in bytes.fromhex(digest))
        entries.append(f'    {{ {number}, L"{relative}", {len(data)}, {{ {checksum} }} }},')

    (work / 'Runtime.rc').write_text('\n'.join(resources) + '\n', encoding='utf-8')
    (work / 'Runtime.inc').write_text('\n'.join(entries) + '\n', encoding='utf-8')


if __name__ == '__main__':
    pack(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
