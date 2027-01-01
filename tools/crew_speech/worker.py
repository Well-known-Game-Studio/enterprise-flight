"""Shared local worker for block and streaming speech adapters."""
import faulthandler
import os
from pathlib import Path
import re
import signal
import sys
import time

if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    # The game starts this without a console. Its last line says there why the voices ended, a missing package included,
    # so this comes before anything that has to be installed.
    try:
        sys.stderr = open(Path(sys.argv[2]).parent / 'worker.log', 'w', encoding='utf-8', errors='backslashreplace', buffering=1)
    except OSError:
        pass  # The voices do without it.
    else:
        faulthandler.enable()  # A crash inside a library says where.

import numpy as np

from speech import RATE, load_adapter, plan, unpack, valid_clip_size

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


def publish(clip, target):
    # A virus scanner may hold a file that was written just now.
    for _ in range(10):
        try:
            return os.replace(clip, target)
        except PermissionError:
            time.sleep(.02)
    os.replace(clip, target)


def process(job, cache, render):
    """A job owns its partial file. Only a complete, valid utterance enters the cache."""
    line = plan(unpack(job.read_text('utf-8-sig')))
    key = line.key
    if key != job.stem[2:34]:
        raise ValueError('payload mismatch')
    target = cache / (key + '.pcm')
    if target.is_file() and valid_clip_size(target.stat().st_size):
        return
    speculative = job.name.startswith('3-')
    warm = speculative or job.name.startswith('2-')
    # A low-priority all-clear can wait for one more decoder block.
    # Avoid a gap mid-sentence when the game and inference contend for Metal.
    prebuffer = PREBUFFER * (2 if line.delivery.act == 'recovery' and job.name.startswith('1-') else 1)
    # Some adapters make the whole line before they yield. The work is done by then, so the clip is kept even if the
    # game has dropped the line or something more urgent waits: it is likely to be asked for again.
    whole = getattr(render, 'whole_line', False)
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
                if not whole and not job.exists():
                    return
                if warm and not whole:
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
        if not valid_clip_size(size) or not audible:
            raise ValueError('short or silent clip')
        if whole or job.exists():
            publish(active, target)
            try:
                prune(cache)
            except OSError as exc:
                print('prune:', exc, file=sys.stderr)  # The new clip is good all the same.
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
        except OSError:
            continue  # Unreal cancelled the request during enumeration, or something holds the file.
    return min(jobs)[2] if jobs else None


def serve(root, queue, model):
    cache = queue.parent / 'clips'
    cache.mkdir(exist_ok=True)
    render = load_adapter(model, root)
    idle_after = 0.
    heard = time.time()
    while queue.exists():
        try:
            heard = (queue / 'alive').stat().st_mtime
        except OSError:
            pass  # The game may be writing it. What was last known stands.
        if time.time() - heard >= 90:
            break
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
            try:
                if job.exists():  # Or the game has dropped it, and there is nothing to tell.
                    print(f'{job.stem}: {type(exc).__name__}: {exc}', file=sys.stderr)
                    job.with_suffix('.error').write_text(f'{type(exc).__name__}: {exc}', encoding='utf-8')
            except OSError:
                pass
        finally:
            if job.name.startswith(('0-', '1-')):
                idle_after = time.monotonic() + .4
            if not deferred:
                try:
                    job.unlink(missing_ok=True)
                except OSError:
                    time.sleep(.025)  # Held by something else. It is found again, and by then its clip is there.


if __name__ == '__main__':
    # Unreal sends SIGTERM at shutdown. Unwind active jobs and let Python
    # release the model runtime's multiprocessing resources before exit.
    def shutdown(signum, frame):
        raise SystemExit(0)

    if os.name == 'posix':
        signal.signal(signal.SIGTERM, shutdown)
    serve(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
