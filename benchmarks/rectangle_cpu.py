"""Raven rectangle comparison. Start one instance and measure just its CPU."""
import csv
import ctypes as ct
from datetime import datetime
import os
from pathlib import Path
import subprocess
import sys
import time

root = Path(__file__).resolve().parent
mode = sys.argv[1]
if mode not in ('retained', 'canvas', 'popup'):
    raise SystemExit('Expected retained, canvas or popup')
stamp = datetime.now().strftime('%Y%m%d-%H%M%S-%f')
folder = root / 'Results' / (mode + '-' + stamp)
folder.mkdir(parents=True)
env = dict(os.environ, PLAN_PAINT_PREVIEW=mode)
for key in ('APPDATA', 'LOCALAPPDATA'):
    directory = folder / key
    directory.mkdir()
    env[key] = str(directory)
threads = os.cpu_count() or 1
kernel = ct.WinDLL('kernel32', use_last_error=True)


def cpu(process):
    values = [ct.c_uint64() for i in range(4)]
    if not kernel.GetProcessTimes(ct.c_void_p(int(process._handle)), *(ct.byref(v) for v in values)):
        raise ct.WinError(ct.get_last_error())
    return (values[2].value + values[3].value) / 10000000


def report(line, rows):
    fields = line.strip().split(',')
    if fields[0] != 'rectangle' or len(fields) != 10:
        if 'rectangle-preview=fallback' in line:
            print('Fallback to retained preview. Exclude this drag.')
        return
    moves, grants, paints, regular, canvas, popup, fallback = map(int, fields[1:8])
    duration, used = map(float, fields[-2:])
    if duration <= 0:
        return
    one = 100 * used / duration
    machine = one / threads
    valid = (not fallback and [regular, canvas, popup][('retained', 'canvas', 'popup').index(mode)] > 0)
    rows.writerow([mode, duration, used, round(one, 3), round(machine, 3), moves, grants, paints,
                   regular, canvas, popup, fallback, valid])
    print(f'\n  Drag {duration:.2f}s   CPU {machine:.2f}% machine   {one:.1f}% of one core')
    print(f'  {moves} positions   {grants} opportunities   {paints} canvas paints')
    if not valid:
        print('  Exclude this drag. No matching publication or a fallback occurred.')
    print(flush=True)


print(f'Plan Paint   {mode.upper()}   {threads} logical processors')
print('Hold the left button and drag the rectangle for about ten seconds.')
print('Release for the average. Undo with Ctrl+Z before the next drag.')
print('Close Plan Paint to finish. Results are in', folder, flush=True)
with (folder / 'events.log').open('wb') as log, (folder / 'events.log').open('rb') as reader, \
        (folder / 'gestures.csv').open('w', newline='') as gestures, \
        (folder / 'cpu.csv').open('w', newline='') as samples:
    rows = csv.writer(gestures)
    rows.writerow(['mode', 'wall_s', 'cpu_s', 'core_pct', 'machine_pct', 'positions', 'grants',
                   'canvas_paints', 'retained', 'canvas', 'popup', 'failures', 'valid'])
    cpu_rows = csv.writer(samples)
    cpu_rows.writerow(['elapsed_s', 'core_pct', 'machine_pct'])
    app = subprocess.Popen([str(root / 'app' / 'plan-paint.exe')], cwd=root / 'app', env=env, stderr=log)
    start = last = time.perf_counter()
    prior = cpu(app)
    while True:
        try:
            app.wait(timeout=1)
        except subprocess.TimeoutExpired:
            pass
        now = time.perf_counter()
        current = cpu(app)
        pct = (current - prior) * 100 / (now - last)
        prior, last = current, now
        cpu_rows.writerow([round(now - start, 3), round(pct, 3), round(pct / threads, 3)])
        print(f'  {now-start:5.1f}s    {pct/threads:5.2f}% machine   {pct:6.1f}% of one core', flush=True)
        for raw in reader:
            report(raw.decode('utf-8', errors='replace'), rows)
        samples.flush()
        gestures.flush()
        if app.poll() is not None:
            break
print('Plan Paint exit code', app.returncode)
