#!/usr/bin/env python3
"""Package a Metalio E-Ink4-Plus OTA binary and generate manifest.json for HTTPS OTA."""

import argparse
import datetime
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
BOARD = 'metalio_e_ink4_plus'
LAYOUT = 'ota7'
PROJECT = 'meta_page_ota7'
SLOT_BYTES = 7 * 1024 * 1024
ESP32S31_CHIP_ID = 32
DESCRIPTION_OFFSET = 32
APP_DESC_MAGIC = 0xABCD5432
DEFAULT_BASE_URL = 'https://raw.githubusercontent.com/trantrungkienvt/meta-page-metalio4plus/gh-pages/'
NUMBER = r'(?:0|[1-9][0-9]{0,8})'
RELEASE_RE = re.compile(rf'{NUMBER}\.{NUMBER}\.{NUMBER}(?:-(?:beta|rc)\.[1-9][0-9]{{0,8}})?')


def read_schema_defaults() -> tuple[int, int]:
    header = (ROOT / 'firmware/components/reader_sync/include/pico_page/update.h').read_text(encoding='utf-8')
    match = re.search(r'progress_schema = (\d+), config_schema = (\d+);', header)
    if not match:
        raise ValueError('Could not read progress_schema / config_schema from update.h')
    return int(match.group(1)), int(match.group(2))


def verify_esp32s31_image(image: bytes) -> tuple[str, str]:
    if len(image) < DESCRIPTION_OFFSET + 256 or image[0] != 0xE9:
        raise ValueError('Not a valid ESP application image')
    if image[1] > 16:
        raise ValueError('Image has more than 16 segments')
    offset, checksum = 24, 0xEF
    for _ in range(image[1]):
        if offset + 8 > len(image):
            raise ValueError('Image is truncated')
        length, = struct.unpack_from('<I', image, offset + 4)
        offset += 8
        if offset + length > len(image) or length % 4:
            raise ValueError('Image segment is invalid or truncated')
        for word in struct.iter_unpack('<I', image[offset:offset + length]):
            checksum ^= word[0] ^ (word[0] >> 8) ^ (word[0] >> 16) ^ (word[0] >> 24)
        offset += length
    offset = (offset | 15) + 1
    if offset > len(image) or image[offset - 1] != (checksum & 0xFF):
        raise ValueError('Image XOR checksum does not match')
    if image[23] != 1 or offset + 32 != len(image):
        raise ValueError('Image is missing its appended SHA-256 digest')
    if image[offset:offset + 32] != hashlib.sha256(image[:offset]).digest():
        raise ValueError('Image appended SHA-256 does not match')
    chip_id, = struct.unpack_from('<H', image, 12)
    if chip_id != ESP32S31_CHIP_ID:
        raise ValueError(f'Expected ESP32-S31 chip_id {ESP32S31_CHIP_ID}, got {chip_id}')
    magic, = struct.unpack_from('<I', image, DESCRIPTION_OFFSET)
    if magic != APP_DESC_MAGIC:
        raise ValueError('Invalid esp_app_desc_t magic word')
    version = image[DESCRIPTION_OFFSET + 16:DESCRIPTION_OFFSET + 48].split(b'\0', 1)[0].decode('utf-8')
    project = image[DESCRIPTION_OFFSET + 48:DESCRIPTION_OFFSET + 80].split(b'\0', 1)[0].decode('utf-8')
    if project != PROJECT:
        raise ValueError(f'Expected project {PROJECT}, got {project}')
    if not RELEASE_RE.fullmatch(version):
        raise ValueError(
            f'Image version "{version}" is not a clean release version (X.Y.Z). '
            'Rebuild with PICO_PAGE_CLEAN_VERSION=1.'
        )
    if len(image) > SLOT_BYTES:
        raise ValueError(f'Image size {len(image)} exceeds 7 MiB OTA slot ({SLOT_BYTES} bytes)')
    return version, project


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        '--image',
        type=Path,
        default=ROOT / 'firmware/build-metalio4plus/meta_page_ota7.bin',
        help='Path to built meta_page_ota7.bin',
    )
    parser.add_argument(
        '--out',
        type=Path,
        default=ROOT / 'firmware/build-metalio4plus/ota-release',
        help='Output directory for manifest.json and the versioned .bin file',
    )
    parser.add_argument(
        '--base-url',
        default=DEFAULT_BASE_URL,
        help='Direct HTTPS base URL ending with / (no 302 redirects)',
    )
    parser.add_argument(
        '--notes',
        default='Firmware update for Metalio E-Ink4-Plus.',
        help='Release notes text (Markdown)',
    )
    parser.add_argument(
        '--notes-file',
        type=Path,
        help='Optional UTF-8 file containing release notes (overrides --notes)',
    )
    parser.add_argument(
        '--published',
        default=datetime.date.today().isoformat(),
        help='Publish date in YYYY-MM-DD format',
    )
    args = parser.parse_args()

    if not args.base_url.startswith('https://') or not args.base_url.endswith('/'):
        sys.exit('Error: --base-url must start with https:// and end with /')
    datetime.date.fromisoformat(args.published)

    image = args.image.read_bytes()
    version, _ = verify_esp32s31_image(image)
    progress_schema, config_schema = read_schema_defaults()
    notes = args.notes_file.read_text(encoding='utf-8').strip() if args.notes_file else args.notes.strip()

    filename = f'meta-page-{version}-{BOARD}.bin'
    manifest = {
        'manifest': 2,
        'board': BOARD,
        'layout': LAYOUT,
        'version': version,
        'published_at': args.published,
        'url': args.base_url + filename,
        'size': len(image),
        'sha256': hashlib.sha256(image).hexdigest(),
        'data_schema': {
            'progress': progress_schema,
            'config': config_schema,
        },
        'notes': notes,
    }
    payload = json.dumps(manifest, ensure_ascii=False, indent=2) + '\n'
    if len(payload.encode('utf-8')) > 32 * 1024:
        sys.exit('Error: manifest.json exceeds 32 KiB limit')

    args.out.mkdir(parents=True, exist_ok=True)
    for old in args.out.glob(f'*-{BOARD}.bin'):
        old.unlink()
    (args.out / filename).write_bytes(image)
    (args.out / 'manifest.json').write_text(payload, encoding='utf-8')

    print(f'Packaged OTA release {version}:')
    print(f'  Binary:   {args.out / filename} ({len(image):,} bytes)')
    print(f'  Manifest: {args.out / "manifest.json"}')
    print(f'  SHA-256:  {manifest["sha256"]}')


if __name__ == '__main__':
    main()
