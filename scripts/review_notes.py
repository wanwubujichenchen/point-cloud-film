"""Normalize UTF-8, non-drop review markers. No edits to sources. Python 3.9+."""
import argparse
import json
import re
import sys
from collections import Counter
from fractions import Fraction
from pathlib import Path


def rate(value):
    """Require a positive integer or explicit rational, never guess a decimal."""
    if not re.fullmatch(r"[1-9]\d*(?:/[1-9]\d*)?", value):
        raise ValueError(f"expected integer or rational fps, got {value!r}")
    return Fraction(value)


def normalize(text, *, rates=None, uniform=None, target=None):
    if bool(rates) == bool(uniform):
        raise ValueError("specify either an explicit rate map or one known uniform fps")
    rows = []
    hits = Counter()
    by_label = Counter()
    for line, raw in enumerate(text.splitlines(), 1):
        if not raw.strip():
            continue
        # Preserve an empty last field. Never split body on regular spaces.
        parts = re.split(r"[\t\u3000]", raw, maxsplit=3)
        if len(parts) < 3:
            raise ValueError(f"line {line}: need time, version, chapter and note fields")
        stamp, label = (s.strip() for s in parts[:2])
        if not label:
            raise ValueError(f"line {line}: missing version label")
        match = re.fullmatch(r"(\d+):([0-5]\d):(\d{2,})", stamp)
        if not match:
            raise ValueError(f"line {line}: expected MM:SS:FF (non-drop)")
        fps = uniform if uniform is not None else rates.get(label)
        if not fps:
            raise ValueError(f"line {line}: unknown rate for {label!r}")
        m, s, f = map(int, match.groups())
        fps = Fraction(fps)
        nominal = round(fps)
        if nominal <= 0 or f >= nominal:
            raise ValueError(f"line {line}: invalid frame label {stamp} for {fps}")
        frame = (60 * m + s) * nominal + f
        elapsed = frame / fps
        tick = elapsed * (target or fps)
        hits[label, frame] += 1
        by_label[label] += 1
        # Some exports have a blank trailing separator after prose glued to a
        # chapter. Flag ambiguous "empty" records instead of losing that text.
        separated = (len(parts) == 4 and bool(parts[2].strip()) and
                     (bool(parts[3].strip()) or not re.search(r" {2,}|[。？！]", parts[2])))
        chapter = parts[2].strip() if separated else None
        body = parts[3] if separated else None
        state = ("unseparated" if not separated else
                 "comment" if body.strip() else "position")
        rows.append(dict(line=line, raw=raw, stamp=stamp, label=label, fps=str(fps),
                         chapter=chapter, body=body, state=state, frame=frame,
                         occurrence=hits[label, frame], seconds=str(elapsed),
                         target_fps=str(target or fps), target_exact=str(tick),
                         nearest_frame=(2*tick.numerator + tick.denominator)//(2*tick.denominator)))
    if not rows:
        raise ValueError("empty review file")
    return dict(count=len(rows), by_label=dict(by_label),
                by_state=dict(Counter(r["state"] for r in rows)),
                repeated_rows=sum(n-1 for n in hits.values()), rows=rows)


def timecode(frame, fps):
    nominal = round(fps)
    if nominal <= 0:
        raise ValueError("target fps is too low for a non-drop timecode")
    seconds, f = divmod(frame, nominal)
    m, s = divmod(seconds, 60)
    return f"{m:02}:{s:02}:{f:02}"


def cell(value):
    # Preserve the literal source in JSON. Neutralize spreadsheet formulas in CSV.
    if isinstance(value, str) and (value.lstrip().startswith(("=", "+", "-", "@", "＝", "＋", "－", "＠"))
                                   or value.startswith(("\t", "\r", "\n"))):
        return "'" + value
    return value


def sheet_rows(plan, report, source, same_cut=False):
    """Map markers into one verified edit. Keep coincident rows distinct."""
    from cut_check import samples, validate
    from bisect import bisect_right
    summary, _ = validate(plan)
    fps = Fraction(summary["fps"])
    if len(report["by_label"]) > 1 and not same_cut:
        raise ValueError("multiple labels: only use --same-cut for time-aligned versions of one edit")
    starts = [s["start"] for s in plan["segments"]]
    ticks = Counter(Fraction(r["seconds"]) * fps for r in report["rows"])
    markers = [[] for _ in starts]
    for r in report["rows"]:
        tick = Fraction(r["seconds"]) * fps
        if not 0 <= tick < plan["frames"]:
            raise ValueError(f"line {r['line']}: marker outside timeline")
        # Locate by the exact event. Rounding must not move a note across a cut.
        i = bisect_right(starts, tick) - 1
        end = plan["segments"][i]["stop"]
        near = min((2*tick.numerator + tick.denominator)//(2*tick.denominator), end-1)
        markers[i].append((tick, near, r))
    rows = [["类别", "段号", "目标 fps", "入帧或段内定位", "出帧不含", "入点或定位", "出点不含",
             "每声道起采样或定位", "每声道止采样不含", "目标精确帧", "同刻条数", "来源",
             "行号", "原版", "原 fps", "原时码", "原章节", "状态", "正文或待拆原行", "段落动作"]]
    for segment, bound, subset in zip(plan["segments"], summary["sample_bounds"], markers):
        a, b = segment["start"], segment["stop"]
        base = [segment["id"], str(fps)]
        rows.append(["剪辑段", *base, a, b, timecode(a, fps), timecode(b, fps), *bound["samples"],
                     *([""] * 10), segment.get("beat", "")])
        for tick, near, r in sorted(subset, key=lambda item: item[0]):
            body = r["raw"] if r["state"] == "unseparated" else r["body"]
            rows.append(["定位点", *base, near, "", timecode(near, fps), "",
                         samples(near, fps, plan["sample_rate"]), "", str(tick), ticks[tick],
                         source, r["line"], r["label"], r["fps"], r["stamp"],
                         r["chapter"], r["state"], body, ""])
    return [[cell(v) for v in row] for row in rows]


def export_sheet(path, rows):
    import csv
    if path.suffix.lower() != ".csv":
        raise ValueError("choose a new .csv file")
    with path.open("x", encoding="utf-8-sig", newline="") as handle:
        csv.writer(handle, quoting=csv.QUOTE_ALL).writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--fps", help="uniform source rate, e.g. 24 or 24000/1001")
    group.add_argument("--label-rate", action="append", metavar="LABEL=FPS",
                       help="exact version label, repeat once per label")
    parser.add_argument("--target", help="target rate, without editorial retiming")
    parser.add_argument("--plan", type=Path, help="cut.json of this edit for the review sheet")
    parser.add_argument("--sheet", type=Path, help="new CSV file, requires --plan")
    parser.add_argument("--same-cut", action="store_true", help="confirm all labels share one timeline")
    args = parser.parse_args()
    if bool(args.sheet) != bool(args.plan) or (args.same_cut and not args.sheet):
        parser.error("use --sheet and --plan together, optionally with --same-cut")
    try:
        rates = {}
        for spec in args.label_rate or ():
            key, sep, value = spec.rpartition("=")
            if not key or not sep or key in rates:
                raise ValueError(f"invalid or duplicate label {spec!r}")
            rates[key] = rate(value)
        target = rate(args.target) if args.target else None
        if args.plan:
            plan = json.loads(args.plan.read_text(encoding="utf-8-sig"))
            display_fps = rate(str(plan["fps"]))
            if target and display_fps != target:
                raise ValueError("target differs from plan fps")
            target = display_fps
        result = normalize(args.source.read_text(encoding="utf-8-sig"), rates=rates,
                           uniform=rate(args.fps) if args.fps else None, target=target)
        if args.sheet:
            rows = sheet_rows(plan, result, args.source.name, args.same_cut)
            export_sheet(args.sheet, rows)
            result["sheet"] = {"name": args.sheet.name, "rows": len(rows)-1}
    except (OSError, ValueError, TypeError, KeyError) as error:
        parser.error(str(error))
    sys.stdout.reconfigure(encoding="utf-8")
    print(json.dumps(result, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
