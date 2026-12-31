"""Build an offline audition or a named Unreal bank from exact crew requests."""
import argparse
import json
import os
from pathlib import Path
import re
import tempfile
import time

import numpy as np

from speech import RATE, load_adapter, plan, registry, unpack


def bank_directory(root, engine, name):
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,48}', name):
        raise ValueError('use a bank name of 1-48 letters, digits, underscores or hyphens')
    config = registry()[engine]
    folder = root / 'Banks' / name
    if config.get('Banks') == 'versioned':
        return folder / engine / config['Revision']
    if config.get('Banks') == 'yes':
        return folder
    raise ValueError('adapter does not support named banks')


def requests(source):
    if source.is_file():
        return [plan(row) for row in json.loads(source.read_text(encoding='utf-8'))]
    result = []
    for path in sorted(source.glob('*.request')):
        line = plan(unpack(path.read_text(encoding='utf-8-sig')))
        if path.stem != line.key:
            raise ValueError('mismatched or incomplete rehearsal request: ' + path.name)
        result.append(line)
    if not result:
        raise ValueError('no rehearsal requests in ' + str(source))
    return result


def valid_clip(data):
    if not 9600 <= len(data) <= 48*RATE or len(data) % 2:
        return False
    return bool(np.any(np.abs(np.frombuffer(data, dtype='<i2').astype('i')) > 200))


def build(engine, root, lines, output, resume=False, only=None):
    output.mkdir(exist_ok=True, parents=True)
    synth = None
    made = reused = 0
    for i in range(len(lines)) if only is None else only:
        line = lines[i]
        dest = output / (line.key + '.pcm')
        if resume and dest.is_file() and dest.stat().st_size <= 48*RATE and valid_clip(dest.read_bytes()):
            reused += 1
            continue
        if synth is None:
            start = time.perf_counter()
            synth = load_adapter(engine, root)
            print('Loaded in', round(time.perf_counter()-start, 3), flush=True)
        start = time.perf_counter()
        data = b''.join(synth(line))
        if not valid_clip(data):
            raise ValueError('invalid bank clip ' + line.key)
        temp = tempfile.NamedTemporaryFile(dir=output, suffix='.part', delete=False)
        try:
            with temp:
                temp.write(data)
            os.replace(temp.name, dest)
        finally:
            Path(temp.name).unlink(missing_ok=True)
        made += 1
        print(i, line.key, round(time.perf_counter()-start, 3), round(len(data)/(2*RATE), 3),
              line.delivery.tone, flush=True)
    return made, reused


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=registry().sections())
    parser.add_argument('root', type=Path)
    parser.add_argument('lines', type=Path, help='JSON audition or Unreal requests directory')
    parser.add_argument('output', nargs='?', type=Path)
    parser.add_argument('--bank', help='named bank, resume already prepared clips')
    parser.add_argument('--replace', action='store_true', help='regenerate existing named bank clips')
    parser.add_argument('--only', nargs='+', type=int)
    args = parser.parse_args()
    if (args.output is None) == (args.bank is None):
        parser.error('choose an output directory or --bank NAME')
    lines = requests(args.lines)
    if args.only and any(i < 0 or i >= len(lines) for i in args.only):
        parser.error('row index out of range')
    output = args.output or bank_directory(args.root, args.engine, args.bank)
    made, reused = build(args.engine, args.root, lines, output, resume=args.bank is not None and not args.replace,
                         only=args.only)
    print(f'{made} prepared, {reused} reused in {output}')


if __name__ == '__main__':
    main()
