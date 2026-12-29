"""Check a flat CFR timeline, an optional local print and an optional locked cut.
Python 3.9+. Inputs are read-only. Packet comparisons target simple local MP4 files.
"""
import argparse
import json
import re
import subprocess
import sys
from fractions import Fraction as F
from pathlib import Path


def check(condition, message):
    if not condition:
        raise ValueError(message)


def whole(n, name, low=0):
    check(type(n) is int and n >= low, f"{name}: expected integer >= {low}")
    return n


def samples(frame, fps, hz):
    # Round absolute boundaries first, then subtract, avoiding segment drift.
    value = F(frame * hz, 1) / fps
    return (2 * value.numerator + value.denominator) // (2 * value.denominator)


def span(pair, limit, label):
    check(isinstance(pair, list) and len(pair) == 2, f"{label}: expected [start, stop]")
    a, b = (whole(i, label) for i in pair)
    check(a < b <= limit, f"{label}: invalid [{a}, {b})")
    return a, b


def validate(plan):
    check(isinstance(plan, dict), "expected a JSON object")
    raw = str(plan["fps"])
    check(re.fullmatch(r"[1-9]\d*(?:/[1-9]\d*)?", raw), "use an integer or rational fps")
    fps = F(raw)
    total = whole(plan["frames"], "frames", 1)
    hz = whole(plan["sample_rate"], "sample_rate", 1)
    check(plan["audio"] in ("none", "required", "optional"), "invalid audio policy")
    size = plan.get("size")
    if size is not None:
        check(isinstance(size, list) and len(size) == 2, "size must be [width,height]")
        for dim in size:
            whole(dim, "size", 1)
    ids, bounds, cursor = set(), [], 0
    check(isinstance(plan["segments"], list), "segments must be a list")
    for item in plan["segments"]:
        key = item["id"]
        check(isinstance(key, str) and key.strip() and key not in ids, f"invalid/duplicate id {key}")
        ids.add(key)
        a, b = span([item["start"], item["stop"]], total, key)
        check(a == cursor, f"{key}: expected start {cursor}, found {a} (gap or overlap)")
        bounds.append({"id": key, "samples": [samples(i, fps, hz) for i in (a, b)]})
        cursor = b
    check(cursor == total, f"timeline ends at {cursor}, expected {total}")
    allowed = set()
    check(isinstance(plan.get("edits", []), list), "edits must be a list")
    for row in plan.get("edits", []):
        a, b = span(row["change"], total, "change")
        x, y = span(row["reencode"], total, "reencode")
        check(x <= a and b <= y, "change extends outside the reencode window")
        allowed.update(range(x, y))
    return dict(fps=str(fps), frames=total, seconds=str(total / fps),
                total_samples=samples(total, fps, hz), segments=len(bounds),
                sample_bounds=bounds, allowed_frames=len(allowed)), allowed


def run(command):
    proc = subprocess.run(command, stdin=subprocess.DEVNULL, capture_output=True)
    if proc.returncode or proc.stderr.strip():
        raise ValueError(proc.stderr.decode("utf-8", "replace")[-900:] or f"exit {proc.returncode}")
    return proc.stdout


def inspect(path, plan, probe, compare):
    # A Windows volume may allow reading a file but deny a final-path query.
    path = path.absolute()
    check(path.is_file(), f"not a file: {path}")
    cmd = [probe, "-v", "error", "-protocol_whitelist", "file"]
    info = json.loads(run(cmd + ["-show_streams", "-of", "json", str(path)]))
    video = [s for s in info["streams"] if s["codec_type"] == "video"]
    audio = [s for s in info["streams"] if s["codec_type"] == "audio"]
    check(len(video) == 1 and len(audio) <= 1, "expected one video and at most one audio stream")
    v, fps, total = video[0], F(str(plan["fps"])), plan["frames"]
    width = [v["width"], v["height"]]
    check(plan.get("size", width) == width, "resolution differs")
    check(F(v["avg_frame_rate"]) == fps, "frame rate differs")
    tick = F(v["time_base"])
    check(0 < tick <= 1/fps, "time base too coarse")
    check(abs(int(v["duration_ts"]) * tick - total / fps) <= tick/2, "video duration differs")
    check(plan["audio"] != "none" or not audio, "unexpected audio")
    check(plan["audio"] != "required" or audio, "missing audio")
    offset = None
    if audio:
        a, hz = audio[0], plan["sample_rate"]
        check(int(a["sample_rate"]) == hz, "audio sample rate differs")
        atick = F(a["time_base"])
        check(abs(int(a["start_pts"]) * atick * hz) <= 1, "nonzero audio start")
        offset = (int(a["duration_ts"]) * atick - total / fps) * hz
        check(abs(offset) <= whole(plan.get("audio_tolerance_samples", 1), "audio_tolerance_samples"),
              f"declared audio duration differs by {offset} samples")

    def packets(selector):
        flags = ["-show_data_hash", "sha256"] if compare else []
        fields = "packet=pts,dts,duration,flags,data_hash" if compare else "packet=pts"
        return json.loads(run(cmd + ["-select_streams", selector, "-show_packets",
                              "-show_entries", fields, *flags, "-of", "json", str(path)]))["packets"]

    # Presentation order matters when B-frames are present.
    rows = sorted(packets("v:0"), key=lambda p: int(p["pts"]))
    check(len(rows) == total, f"video packets: {len(rows)}, expected {total}")
    previous = None
    for i, pkt in enumerate(rows):
        pts = int(pkt["pts"])
        check(pts != previous and abs(pts * tick - i / fps) <= tick/2,
              f"off-grid or repeated PTS at frame {i}")
        previous = pts
    sound = packets("a:0") if audio and compare else []
    if compare:
        check(not audio or sound, "empty audio packet list")
        for pkt in rows + sound:
            check(pkt.get("data_hash", "").startswith("SHA256:"), "missing packet hash")
    fields = ("codec_name", "profile", "time_base", "width", "height", "pix_fmt", "color_space",
              "color_range", "color_transfer", "color_primaries", "sample_rate", "channels", "channel_layout")
    specs = [{k: stream.get(k) for k in fields if k in stream} for stream in video + audio]
    return dict(file=path.name, streams=specs, video_packets=len(rows),
                audio_delta_samples=str(offset) if audio else None), rows, sound


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plan", type=Path)
    parser.add_argument("--media", type=Path)
    parser.add_argument("--baseline", type=Path, help="same edit grid, locked audio and unedited packets")
    parser.add_argument("--ffprobe", default="ffprobe")
    parser.add_argument("--decode", action="store_true", help="decode the whole candidate with FFmpeg")
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--bounds", action="store_true", help="include per-segment audio sample boundaries")
    args = parser.parse_args()
    try:
        plan = json.loads(args.plan.read_text(encoding="utf-8-sig"))
        result, allowed = validate(plan)
        if not args.bounds:
            result.pop("sample_bounds")
        check(args.media or not (args.baseline or args.decode), "specify --media first")
        if args.media:
            new, frames, audio = inspect(args.media, plan, args.ffprobe, bool(args.baseline))
            result["candidate"] = new
            if args.baseline:
                check(not args.media.samefile(args.baseline), "baseline and candidate are the same file")
                check(len(allowed) < plan["frames"], "no preserved frames to compare")
                old, base, sound = inspect(args.baseline, plan, args.ffprobe, True)
                check(new["streams"] == old["streams"], "stream metadata changed")
                check(audio == sound, "audio packets changed")
                diff = [i for i, (a, b) in enumerate(zip(frames, base)) if a != b]
                outside = [i for i in diff if i not in allowed]
                check(not outside, f"changed packets outside allowed windows: {outside[:10]}")
                result["comparison"] = dict(baseline=old["file"], changed_video_packets=len(diff),
                                            preserved_outside=len(frames)-len(allowed),
                                            matched_audio_packets=len(audio))
            if args.decode:
                run([args.ffmpeg, "-v", "error", "-xerror", "-nostdin", "-protocol_whitelist", "file",
                     "-i", str(args.media.absolute()), "-map", "0:v:0", "-map", "0:a:0?", "-f", "null", "-"])
                result["decoded_candidate"] = True
    except (KeyError, TypeError, ValueError, OSError, ZeroDivisionError, OverflowError) as error:
        parser.error(str(error))
    sys.stdout.reconfigure(encoding="utf-8")
    print(json.dumps(result, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
