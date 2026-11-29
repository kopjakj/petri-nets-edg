#!/usr/bin/env python3
"""Independently replay the archived RP2040 UART traces against the C net
definitions in ../explorer/nets.h (no emulator needed).

For every trace: each firing must be enabled in the reference marking,
release/request lines must name a transition of the net, every other line
must be a known banner, the reference reachability graph is enumerated, and
the model predicate is evaluated on every reference marking (it describes the
reference net, not the local place counts that drive the LEDs)."""
from collections import deque
import gzip
from pathlib import Path
import re
import sys

here = Path(__file__).resolve().parent
header = (here.parent / "explorer" / "nets.h").read_text()


def array(block, field):
    return re.search(r"\." + field + r"\s*=\s*\{([^{}]*)\}", block, re.S).group(1)


def integers(text):
    return [int(x) for x in re.findall(r"\d+", text)]


def net(name):
    block = next(b for b in re.split(r"(?=\{ \.name = )", header)
                 if b.startswith('{ .name = "' + name + '"'))
    places = re.findall(r'"([^"]+)"', array(block, 'pname'))
    transitions = re.findall(r'"([^"]+)"', array(block, 'tname'))
    start = tuple(integers(array(block, 'm0')))
    lists = r'\s*=\s*\{((?:\s*\{[^{}]*\}\s*,?)*)\s*\}'
    pre = re.search(r'\.pre' + lists, block).group(1)
    post = re.search(r'\.post' + lists, block).group(1)
    a = re.findall(r'\{([^{}]*)\}', pre)
    b = re.findall(r'\{([^{}]*)\}', post)
    assert len(a) == len(b) == len(transitions) and len(start) == len(places), name
    arcs = {t: (integers(a[i]), integers(b[i])) for i, t in enumerate(transitions)}
    return places, start, arcs


def enabled(marking, arcs, t):
    return all(marking[i] > 0 for i in arcs[t][0])


def fire(marking, arcs, transition):
    pre, post = arcs[transition]
    if any(marking[i] < 1 for i in pre):
        raise ValueError(f"illegal {transition} at {marking}")
    m = list(marking)
    for i in pre:
        m[i] -= 1
    for i in post:
        m[i] += 1
    return tuple(m)


def predicate(name, places, marking):
    m = dict(zip(places, marking))
    if name == 'level-crossing':
        return not m['zone'] or bool(m['gDown'])
    if name == 'car-park':
        return m['FreePlaces'] + sum(m[p] for p in
                                     ('InArea1', 'InArea2', 'OnSlop12', 'OnSlop21')) == 2
    return True


BANNER = re.compile(r'|starting scheduler\.\.\.|tasks=\d+ heap_free=\d+'
                    r'|=== Event-Driven Gates :: cmp [\w -]+ ==='
                    r'|\(distance-descriptor software gates on RP2350 \+ FreeRTOS\)'
                    r'|release inputs: (?:configured, \d+ transition\(s\) keep every offer'
                    r'|none \(version-1 offer rule\))')

MODELS = [('jobshop', 'job-shop'), ('jobshop_rev', 'job-shop-rev'),
          ('levelcrossing', 'level-crossing'), ('parking', 'car-park'),
          ('sensorchoice', 'sensor-choice'), ('sensorchoice_v1', 'sensor-choice')]

failed = False
for filename, name in MODELS:
    places, start, arcs = net(name)
    reached, queue = {start}, deque([start])
    while queue:
        current = queue.popleft()
        assert predicate(name, places, current), (name, current)
        for t in arcs:
            if enabled(current, arcs, t):
                nxt = fire(current, arcs, t)
                if nxt not in reached:
                    reached.add(nxt)
                    queue.append(nxt)

    current, seen, firings, releases, requests, last = start, {start}, 0, 0, 0, 0.0
    try:
        with gzip.open(here / 'results' / f'emu_{filename}.trace.gz', 'rt') as log:
            for line in log:
                stamp, sep, message = line.rstrip('\n').partition('\t')
                assert sep, f'missing timestamp: {line!r}'
                m = re.fullmatch(r'\[(\w+)\s*\] (fire|release|request)', message)
                if m:
                    assert m[1] in arcs, f'unknown transition: {message!r}'
                    if m[2] == 'fire':
                        current = fire(current, arcs, m[1])
                        assert predicate(name, places, current), (name, current)
                        seen.add(current)
                        firings += 1
                        last = float(stamp)
                    elif m[2] == 'release':
                        releases += 1
                    else:
                        requests += 1
                else:
                    assert BANNER.fullmatch(message), f'malformed: {message!r}'
        assert seen <= reached
    except (AssertionError, ValueError) as e:
        print(f'{filename}: FAILED: {e}')
        failed = True
        continue
    dead = not any(enabled(current, arcs, t) for t in arcs)
    end = ('dead marking' if dead else 'a transition enabled') + f' after the last firing at {last:.3f} s'
    print(f'{filename}: {firings} legal firings, {releases} releases, {requests} requests, '
          f'{len(seen)}/{len(reached)} reference markings, 0 malformed lines; {end}')
sys.exit(1 if failed else 0)
