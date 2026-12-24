"""Audit fourth-tier formation events in local standard-client JCLs (plain or gzip)."""

import argparse
import gzip
import json
import re
import statistics
import subprocess
from collections import Counter, defaultdict
from datetime import datetime, timedelta, timezone
from pathlib import Path
from typing import NamedTuple, Optional


class Rule(NamedTuple):
    code: str
    timer: int
    icd: int
    skill: int
    child: Optional[int]
    amount: int


RULES = {
    10015: Rule("tx", 1933, 96, 777, 780, 2),
    10464: Rule("baj", 11380, 32, 16674, None, 1),
    10014: Rule("zxg", 1933, 96, 352, 797, 2),
}
ACTOR = re.compile(rb'^\{(\d+),".*?",\d+,(\d+),')
DAMAGE = re.compile(rb'\[13\]=[1-9]')
SKILLS = {key for r in RULES.values() for key in (r.skill, r.child) if key is not None}
# Lua can write school 1 as the first positional value, e.g. {9414,[13]=9414,...}.
MAGIC_DAMAGE = re.compile(rb'(?:^\{|\[[1-4]\]=)[1-9]')
ZONE = timezone(timedelta(hours=8))


class Skill(NamedTuple):
    frame: int
    line: int
    source: bytes
    skill: int
    result: bytes


class Timer(NamedTuple):
    frame: int
    expiry: int
    source: bytes
    buff: int


def read(path):
    schools, maps = {}, set()
    timers, skills, criticals = defaultdict(list), defaultdict(list), defaultdict(list)
    finishers = defaultdict(list)
    first_hits = {}
    start = None
    opener = gzip.open if path.suffix == '.gz' else open
    with opener(path, 'rb') as stream:
        for number, line in enumerate(stream, 1):
            row = line.rstrip().split(b'\t', 5)
            if len(row) != 6:
                continue
            _, frame, stamp, _, kind, payload = row
            if start is None:
                start = datetime.fromtimestamp(int(stamp), ZONE).date().isoformat()
            if kind == b'1':
                zone = payload.rstrip(b'}').rsplit(b',', 1)[-1]
                if zone.isdigit():
                    maps.add(int(zone))
            elif kind == b'4':
                match = ACTOR.match(payload)
                if match:
                    schools[match[1]] = int(match[2])
            elif kind == b'13' and (b',1933,' in payload or b',11380,' in payload):
                a = payload[1:-1].split(b',', 10)
                if len(a) >= 10 and a[4] in (b'1933', b'11380') and a[1] == b'false' and int(a[5]) > 0:
                    timers[a[0]].append(Timer(int(frame), int(a[6]), a[9], int(a[4])))
            elif kind == b'21':
                a = payload[1:-1].split(b',', 8)
                if len(a) != 9 or a[3] != b'1' or not a[4].isdigit():
                    continue
                key = int(a[4])
                if key in SKILLS:
                    skills[a[1]].append(Skill(int(frame), number, a[0], key, a[8]))
                if DAMAGE.search(a[8]):
                    first_hits.setdefault(a[0], int(frame))
                    if key in (394, 3448):
                        finishers[a[0], int(frame), key].append(number)
                    if a[6] == b'true' and (b'[0]=' in a[8] or MAGIC_DAMAGE.search(a[8])):
                        criticals[a[0], int(frame)].append((number, b'[0]=' in a[8], key))
    if not start or not '2026-10-29' <= start <= '2026-12-24' or not maps.intersection({835, 836, 868}):
        return None
    first_damage = min((f for source, f in first_hits.items() if source in schools), default=None)
    return start, schools, timers, skills, criticals, finishers, first_damage


def gaps(frames):
    return [b - a for a, b in zip(frames, frames[1:])]


def describe(values, icd):
    if not values:
        return {'n': 0}
    return {'n': len(values), 'min': min(values), 'median': statistics.median(values),
            'belowIcd': sum(x < icd for x in values)}


def inspect(owner, rule, timers, skills, criticals, finishers, schools):
    parents = {e.line: e for e in skills if e.skill == rule.skill}
    children = [e for e in skills if e.skill == rule.child and e.source == owner]
    counts = Counter(timers=len(timers), skillRows=len(parents), childRows=len(children))
    sources = Counter()
    samples = defaultdict(list)
    samples['reported'] = gaps([t.frame for t in timers])
    samples['expiry'] = gaps([t.expiry for t in timers])
    samples['child'] = gaps([e.frame for e in children])
    samples['remaining'] = [t.expiry - t.frame for t in timers]
    frames, triggers = [], []
    for timer in timers:
        estimated = timer.expiry - rule.icd
        if rule.child is None:
            # The timer names the attacker for BaDao. Reject periodic hits and other sources.
            counts['selfSource' if timer.source == owner else 'allySource'] += 1
            sources[schools.get(timer.source, 0)] += 1
            candidates = [(abs(f - estimated), line, f, physical, key)
                          for f in range(estimated - 2, estimated + 3)
                          for line, physical, key in criticals.get((timer.source, f), ())]
            hits = [hit[3] for hit in candidates]
            if candidates:
                _, _, frame, physical, key = min(candidates)
                triggers.append([frame, schools.get(timer.source, 0), key, physical])
                counts['multipleCandidates'] += len(candidates) > 1
            counts['nearCrit'] += bool(hits)
            counts['physicalOnly'] += bool(hits) and all(hits)
            counts['magicOnly'] += bool(hits) and not any(hits)
            counts['mixed'] += len(set(hits)) == 2
            frames.append(estimated)
            continue

        matches = [e for e in children if abs(e.frame - estimated) <= 3]
        if len(matches) != 1:
            counts['unresolvedTimer'] += 1
            frames.append(estimated)
            continue
        child = matches[0]
        children.remove(child)
        frames.append(child.frame)
        counts['paired'] += 1
        samples['reportLag'].append(timer.frame - child.frame)
        samples['childOffset'].append(child.frame - estimated)
        counts['zeroDamageHealOnly'] += child.result in (b'{[13]=0,[14]=0}', b'{[14]=0,[13]=0}')
        finisher = 394 if rule.code == 'tx' else 3448
        for line in finishers.get((owner, child.frame, finisher), ()):
            counts['finisherFirst' if line < child.line else 'childFirst'] += 1
        # In these JCLs a nested skill is commonly written before its parent.
        parent = parents.get(child.line + 1)
        if parent and parent.frame == child.frame:
            counts['selfSource' if parent.source == owner else 'allySource'] += 1
            sources[schools.get(parent.source, 0)] += 1
            hits = criticals.get((parent.source, parent.frame), ())
            counts['sameFrameCrit'] += any(line < child.line and physical == (rule.code == 'tx')
                                           for line, physical, _ in hits)
    return counts, samples, frames, sources, triggers


def audit(paths, replay):
    records, rows = [], []
    totals = defaultdict(Counter)
    sources = defaultdict(Counter)
    samples = defaultdict(lambda: defaultdict(list))
    for index, path in enumerate(paths, 1):
        parsed = read(path)
        if not parsed:
            continue
        date, schools, timers, skills, criticals, finishers, first_damage = parsed
        name = path.stem if re.fullmatch(r'jcl-\d+', path.stem) else f'sample-{index}'
        if name in records:
            raise ValueError(f'Duplicate record {name}')
        records.append(name)
        for owner, events in timers.items():
            rule = RULES.get(schools.get(owner))
            if not rule:
                continue
            selected = [t for t in events if t.buff == rule.timer]
            if not selected:
                continue
            counts, metrics, frames, origins, triggers = inspect(
                owner, rule, selected, skills[owner], criticals, finishers, schools)
            totals[rule.code].update(counts)
            sources[rule.code].update(origins)
            for key, values in metrics.items():
                samples[rule.code][key].extend(values)
            origin = min(first_damage, frames[0]) if first_damage is not None else frames[0]
            rows.append(dict(record=name, date=date, code=rule.code, **counts,
                             sourceSchools=origins,
                             frames=[frame - origin for frame in frames]))
            if triggers:
                rows[-1]['criticals'] = [[frame - origin, spec, skill, physical]
                                        for frame, spec, skill, physical in triggers]

    result = dict(source='https://www.jx3box.com/jcl/public', raids=records, totals={}, axes=rows)
    for rule in RULES.values():
        code = rule.code
        stats = samples[code]
        result['totals'][code] = dict(
            raids=len({r['record'] for r in rows if r['code'] == code}),
            sourceSchools=sources[code],
            **totals[code], nominal=totals[code]['timers'] * rule.amount,
            intervals={k: describe(stats[k], rule.icd) for k in ('reported', 'expiry', 'child')},
            histograms={k: dict(sorted(Counter(stats[k]).items()))
                        for k in ('remaining', 'reportLag', 'childOffset') if stats[k]})
    if replay:
        process = subprocess.run([replay.resolve()], input=json.dumps(rows), text=True, capture_output=True)
        if process.returncode:
            raise RuntimeError(process.stderr)
        data = json.loads(process.stdout)
        if len(data['replays']) != len(rows):
            raise ValueError('Incomplete raid replay')
        result['natural'] = data['natural']
        simulated = defaultdict(Counter)
        for row, replayed in zip(rows, data['replays']):
            row['simulation'] = replayed
            counts = simulated[row['code']]
            counts['credited'] += replayed['credited']
            counts['overflow'] += replayed['overflow']
            for _, _, gained in replayed['grants']:
                counts['gain' + str(gained)] += 1
        result['simulation'] = simulated
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', type=Path, nargs='+')
    parser.add_argument('--replay', type=Path, help='Optional compiled raid replay tool')
    args = parser.parse_args()
    report = audit(sorted(set(args.logs), key=lambda p: p.name), args.replay)
    print(json.dumps(report, indent=2))
