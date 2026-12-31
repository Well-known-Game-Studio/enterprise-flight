"""Shared local worker for block and streaming speech adapters."""
import os
from pathlib import Path
import re
import signal
import sys
import time

import numpy as np

if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from speech import RATE, load_adapter, plan, unpack

# An 800 ms model prefix may be shorter after an officer's cadence adjustment.
# Avoid waiting another inference step for officers who speak quickly.
PREBUFFER = RATE * 69 // 100
LIMIT = 96 * 1024 * 1024


def prune(cache):
    total = 0
    for clip in sorted(cache.glob('*.pcm'), key=lambda p: p.stat().st_mtime, reverse=True):
        total += clip.stat().st_size
        if total > LIMIT:
            clip.unlink(missing_ok=True)


def process(job, cache, render):
    """A job owns its partial file. Only a complete, valid utterance enters the cache."""
    line = plan(unpack(job.read_text('utf-8-sig')))
    key = line.key
    if key != job.stem[2:34]:
        raise ValueError('payload mismatch')
    target = cache / (key + '.pcm')
    if target.is_file() and 0 < target.stat().st_size <= RATE * 48 and not target.stat().st_size % 2:
        return
    speculative = job.name.startswith('3-')
    warm = speculative or job.name.startswith('2-')
    # A low-priority all-clear can wait for one more decoder block.
    # Avoid a gap mid-sentence when the game and inference contend for Metal.
    prebuffer = PREBUFFER * (2 if line.delivery.act == 'recovery' and job.name.startswith('1-') else 1)
    temp = job.with_suffix('.part')
    live = job.with_suffix('.live')
    active = temp
    size = 0
    audible = False
    started = time.monotonic()
    try:
        with temp.open('wb') as f:
            for block in render(line):
                if not isinstance(block, bytes) or not block:
                    raise ValueError('expected nonempty PCM bytes')
                if not job.exists():
                    return
                if warm:
                    # Finish a matching call once. Don't repeatedly restart a
                    # speculative render if another exchange displaces it.
                    waiting = next_job(job.parent)
                    if waiting and waiting.name[0] < job.name[0] and waiting.stem[2:34] != key:
                        return None if speculative else 'defer'
                    if speculative and waiting == job:
                        # Leave a slice of GPU time between background blocks.
                        time.sleep(.06)
                # A slow first block can leave a gap in the middle of a conversation.
                # Hold one more block in reserve for routine calls only. The model
                # may finish a short reply first, in which case the cache wins.
                if not size and job.name.startswith('1-') and time.monotonic() - started > PREBUFFER / RATE:
                    prebuffer = 2 * PREBUFFER
                size += len(block)
                if len(block) % 2 or size > RATE * 48:
                    raise ValueError('invalid chunk')
                audible |= bool(np.any(np.abs(np.frombuffer(block, '<i2').astype('i')) > 200))
                f.write(block)
                if os.name != 'nt' and not warm and audible and size >= prebuffer * 2:
                    f.flush()
                    if active == temp:
                        # The open descriptor keeps appending to the renamed file on macOS.
                        os.replace(temp, live)
                        active = live
        if size < 9600 or not audible:
            raise ValueError('short or silent clip')
        if job.exists():
            os.replace(active, target)
            prune(cache)
    finally:
        live.unlink(missing_ok=True)
        temp.unlink(missing_ok=True)


def next_job(queue):
    # The cache key is a digest. Lexical order can put an answer before
    # its question, wasting an entire synthesis step before anyone speaks.
    jobs = []
    for job in queue.glob('*.job'):
        try:
            jobs.append((job.name[0], job.stat().st_mtime_ns, job))
        except FileNotFoundError:
            continue  # Unreal cancelled the request during enumeration.
    return min(jobs)[2] if jobs else None


def serve(root, queue, model):
    cache = queue.parent / 'clips'
    cache.mkdir(exist_ok=True)
    render = load_adapter(model, root)
    idle_after = 0.
    while queue.exists() and time.time() - (queue / 'alive').stat().st_mtime < 90:
        job = next_job(queue)
        if job is None or (job.name.startswith('3-') and time.monotonic() < idle_after):
            time.sleep(.025)
            continue
        deferred = False
        try:
            if not re.fullmatch(r'[0123]-[0-9A-F]{32}-[0-9A-F]{32}', job.stem):
                raise ValueError('bad job name')
            deferred = process(job, cache, render) == 'defer'
        except Exception as exc:
            if job.exists():
                job.with_suffix('.error').write_text(type(exc).__name__)
        finally:
            if job.name.startswith(('0-', '1-')):
                idle_after = time.monotonic() + .4
            if not deferred:
                job.unlink(missing_ok=True)


if __name__ == '__main__':
    # Unreal sends SIGTERM at shutdown. Unwind active jobs and let Python
    # release the model runtime's multiprocessing resources before exit.
    def shutdown(signum, frame):
        raise SystemExit(0)

    if os.name == 'posix':
        signal.signal(signal.SIGTERM, shutdown)
    serve(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
