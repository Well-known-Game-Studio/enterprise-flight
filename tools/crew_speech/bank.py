"""Offline audition and optional exact-line audio bank for the Unreal bridge."""
import argparse
import json
import os
from pathlib import Path
import time

import numpy as np

from speech import load_adapter, plan, registry


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=registry().sections())
    parser.add_argument('root', type=Path)
    parser.add_argument('lines', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--only', nargs='+', type=int)
    args = parser.parse_args()
    rows = json.loads(args.lines.read_text(encoding='utf-8'))
    args.output.mkdir(exist_ok=True, parents=True)
    start = time.perf_counter()
    synth = load_adapter(args.engine, args.root)
    print('Loaded in', round(time.perf_counter()-start, 3), flush=True)
    for i in args.only if args.only is not None else range(len(rows)):
        row = rows[i]
        line = plan(row)
        key = line.key
        start = time.perf_counter()
        pcm = np.frombuffer(b''.join(synth(line)), dtype='<i2')
        if not 4800 <= len(pcm) <= 24*24000 or not np.any(np.abs(pcm.astype('i')) > 200):
            raise ValueError('invalid bank clip')
        temp = args.output / (key+'.part')
        temp.write_bytes(pcm.tobytes())
        os.replace(temp, args.output / (key+'.pcm'))
        print(i, key, round(time.perf_counter()-start, 3), round(len(pcm)/24000, 3), row['tone'], flush=True)


if __name__ == '__main__':
    main()
