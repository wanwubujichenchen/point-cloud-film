"""Render the original 12-second silent study. No project models or media needed.
Python 3.9+, g++ with OpenMP, FFmpeg with libx264. Refuses existing output paths.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def locate(name):
    real = shutil.which(name)
    if not real:
        raise SystemExit("Executable not found: " + name)
    return Path(real).absolute()


def render(args, stage):
    compiler, ffmpeg = locate(args.cxx), locate(args.ffmpeg)
    env = os.environ.copy()
    env["PATH"] = str(compiler.parent) + os.pathsep + env["PATH"]
    env.update(TMPDIR=".", TMP=".", TEMP=".", OMP_NUM_THREADS=str(args.threads))
    # Native MinGW tools can misread a Unicode path printed by another subprocess.
    # Pipe assembler input and use relative ASCII names for the source, object and executable.
    shutil.copyfile(Path(__file__).with_name("beacon.cpp"), stage / "beacon.cpp")
    opts = dict(cwd=stage, env=env)
    subprocess.run([compiler, "-std=c++17", "-O3", "-ffast-math", "-fopenmp", "-pipe",
                    "-c", "-o", "beacon.o", "beacon.cpp"], check=True, **opts)
    linker = ["-static", "-fno-use-linker-plugin"] if os.name == "nt" else []
    subprocess.run([compiler, *linker, "-fopenmp", "-o", "beacon.exe", "beacon.o"], check=True, **opts)
    source = [str(stage / "beacon.exe"), "0", "288", str(args.width)]
    if args.no_reply:
        source.append("no-reply")
    encoder = [ffmpeg, "-nostdin", "-v", "error", "-xerror", "-f", "rawvideo", "-pixel_format", "rgb24",
               "-video_size", f"{args.width}x{args.width*15//32}", "-framerate", "24", "-i", "pipe:0",
               "-an", "-vf", "scale=1280:600:flags=lanczos:out_color_matrix=bt709:out_range=tv,format=yuv420p",
               "-c:v", "libx264", "-preset", "fast", "-crf", "15", "-threads", str(min(args.threads, 4)),
               "-g", "24", "-keyint_min", "24", "-sc_threshold", "0",
               "-color_range", "tv", "-colorspace", "bt709", "-color_primaries", "bt709",
               "-color_trc", "bt709", "-movflags", "+faststart", "study.mp4"]
    with subprocess.Popen(source, stdout=subprocess.PIPE, **opts) as movie:
        try:
            subprocess.run(encoder, stdin=movie.stdout, check=True, **opts)
        finally:
            movie.stdout.close()
        if movie.wait():
            raise RuntimeError("renderer failed to write all frames")
    # Do not replace a file even if it appeared during rendering.
    with (stage / "study.mp4").open("rb") as src, args.output.open("xb") as target:
        shutil.copyfileobj(src, target)
    print(args.output, args.output.stat().st_size)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--work", required=True, type=Path, help="existing writable scratch directory")
    p.add_argument("--cxx", default="g++")
    p.add_argument("--ffmpeg", default="ffmpeg")
    p.add_argument("--width", default=1920, type=int, choices=[1280, 1920, 2560])
    p.add_argument("--threads", default=4, type=int, choices=range(1, 17))
    p.add_argument("--no-reply", action="store_true", help="control take with the cabin unlit")
    args = p.parse_args()
    if args.output.exists() or not args.output.parent.is_dir() or args.output.suffix.lower() != ".mp4":
        p.error("choose a new MP4 path in an existing directory")
    if not args.work.is_dir():
        p.error("scratch directory missing")
    with tempfile.TemporaryDirectory(dir=args.work.absolute(), prefix="beacon-") as tmp:
        render(args, Path(tmp))


if __name__ == "__main__":
    sys.exit(main())
