"""Run an opt-in native rectangle trace in a new isolated test home."""
from pathlib import Path
from collections import Counter
import csv
import os
import statistics
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tests'))
from model_tools_mcp import Session, PROTOCOL_VERSION

def folded(rows):
    """FlameGraph input in exclusive UI-thread CPU nanoseconds."""
    stacks, costs = [], []
    for row in rows:
        parent = int(row['parent'])
        name = row['name']
        cost = int(row['cpu_ns'])
        if parent != -1:
            if not 0 <= parent < len(stacks):
                raise ValueError('invalid trace nesting')
            name = stacks[parent] + ';' + name
            costs[parent] -= cost
        stacks.append(name)
        costs.append(cost)
    totals = Counter()
    for stack, cost in zip(stacks, costs):
        if cost < 0:
            raise ValueError('overlapping CPU intervals')
        totals[stack] += cost
    return ''.join(f'{name} {cost}\n' for name, cost in sorted(totals.items()) if cost)


program = Path(sys.argv[1]).resolve()
out = Path(sys.argv[2]).resolve()
moves = int(sys.argv[3])
out.mkdir(parents=True)
os.chdir(out)
os.environ['PLAN_PAINT_DISPOSABLE_TRACE'] = '1'
held = '--held' in sys.argv
if held:
    os.environ['PLAN_PAINT_TRACE_HELD'] = '1'
else:
    os.environ.pop('PLAN_PAINT_TRACE_HELD', None)
realtime = any(f in sys.argv for f in ('--realtime', '--aligned', '--stagger', '--one-flex', '--two-flex'))
if realtime:
    os.environ['PLAN_PAINT_REALTIME'] = '1'
else:
    os.environ.pop('PLAN_PAINT_REALTIME', None)
if '--latch' in sys.argv and (not held or not realtime or '--immediate' in sys.argv):
    raise ValueError('--latch needs a held real-time frame-paced run')
for flag, key in [('--latch','PLAN_PAINT_LATCH'), ('--one-flex','PLAN_PAINT_ONE_FLEX'), ('--two-flex','PLAN_PAINT_TWO_FLEX'),
                  ('--aligned','PLAN_PAINT_ALIGNED'), ('--stagger','PLAN_PAINT_STAGGER'), ('--fast','PLAN_PAINT_TRACE_FAST'), ('--immediate','PLAN_PAINT_TRACE_IMMEDIATE')]:
    if flag in sys.argv:
        os.environ[key] = '1'
    else:
        os.environ.pop(key, None)
session = Session(str(program), 25, str(out))
try:
    session.request('initialize', {'protocolVersion': PROTOCOL_VERSION, 'capabilities': {},
                                   'clientInfo': {'name': 'rectangle trace', 'version': '1'}})
    session.process.stdin.write(b'{"jsonrpc":"2.0","method":"notifications/initialized"}\n')
    session.process.stdin.flush()
    print(session.call('plan_paint_image_info', {}), flush=True)
    time.sleep(1.5)
    ok, text = session.call('plan_paint_profile_rectangle', {'moves': moves})
    print(ok, text[:300], flush=True)
    if not ok:
        raise RuntimeError(text)
    sample = None
    if '--sample' in sys.argv:
        time.sleep(0.5)
        sample = subprocess.Popen(['/usr/bin/sample',str(session.process.pid),'3','1','-file','sample.txt'])
    deadline = time.monotonic()+45
    while not Path('done.txt').exists() and time.monotonic() < deadline and session.process.poll() is None:
        time.sleep(0.05)
    if sample:
        sample.wait(timeout=25)
    result = Path('done.txt').read_text()
    print(result)
    if not result.startswith(f'paused steps={moves} ') or 'overflow=0' not in result:
        raise RuntimeError(result)
    with open('trace.csv') as source:
        rows = list(csv.DictReader(source))
    if '--latch' in sys.argv:
        rate = 480 if '--fast' in sys.argv else 120
        for row in rows:
            if row['name'] == 'preview frame':
                due = min(moves, int(row['begin_ns']) * rate // 1000000000)
                if int(row['sampled']) < due:
                    raise RuntimeError('late sample predates the latest available endpoint')
    Path('cpu.folded').write_text(folded(rows))
    for name in sorted({r['name'] for r in rows}):
        times = [(int(r['end_ns'])-int(r['begin_ns']))/1e6 for r in rows if r['name']==name]
        print(name,len(times),round(statistics.median(times),3),round(sorted(times)[int(len(times)*.95)],3))
    ok, text = session.call('plan_paint_image_info', {})
    print(text[:245])
    inputs = {int(r['step']): int(r['begin_ns']) for r in rows if r['name']=='dispatch pointer'}
    # The fixture injects one event per main queue tick. Publication and
    # painting run on this same thread. Associate each paint with the last
    # completed publication, even when newer input has already arrived.
    # A target is a scheduler prediction. A retained display callback
    # can complete before the host submits or the compositor scans out.
    published = painted = sampled = target = published_target = 0
    targets = late = 0
    completions = []
    ages = []
    gaps = []
    for row in rows:
        if row['name'] == 'preview frame':
            sampled = int(row['sampled'])
            target = int(row['target_ns'])
        if row['name'] == 'convert and publish':
            published = sampled or int(row['step'])
            published_target = target
        elif row['name'] == 'display' and published > painted:
            painted = published
            completions.append(int(row['end_ns']))
            if published_target:
                targets += 1
                late += int(row['end_ns']) > published_target
            source = painted * 1e9 / (480 if '--fast' in sys.argv else 120) if realtime else inputs[painted]
            ages.append((int(row['end_ns']) - source) / 1e6)
            gaps.append(max(0, int(row['step']) - painted))
    if not ok or (not held and 'pending:' not in text) or (not realtime and len(inputs) != moves) or painted != moves:
        raise RuntimeError(f'gesture incomplete, {len(inputs)} inputs, last painted {painted}')
    intervals = [(b-a)/1e6 for a,b in zip(completions,completions[1:])]
    if intervals:
        print('completed after target, timed previews, p95 completion interval (ms)',
              late, targets, round(sorted(intervals)[int(.95*len(intervals))],3))
    print('distinct previews, median/p95 input to display callback (ms), maximum input gap',
          len(ages), round(statistics.median(ages),3), round(sorted(ages)[int(.95*len(ages))],3), max(gaps))
finally:
    if session.process.poll() is None:
        try:
            session.call('disconnect', {'mode':'hard','discard_unsaved':True})
            session.process.wait(timeout=8)
        except Exception:
            session.process.terminate()
            session.process.wait(timeout=8)
    print(session.process.stderr.read().decode(errors='replace')[-450:])
