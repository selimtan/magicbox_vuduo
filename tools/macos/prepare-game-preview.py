"""Generate the moving lead-in used while Magic Box opens a game snap."""
import argparse
import re
import struct
import subprocess
from pathlib import Path


def prepare(ffmpeg, source, output):
    result = subprocess.run(
        [
            ffmpeg, "-nostdin", "-hide_banner", "-threads", "1",
            "-filter_threads", "1", "-i", source, "-map", "0:v:0", "-an",
            "-vf", "blackdetect=d=0.06:pix_th=0.12,fps=25,"
                   "scale=256:192:force_original_aspect_ratio=decrease:"
                   "force_divisible_by=2:reset_sar=1",
            "-t", "5.2", "-c:v", "mjpeg", "-q:v", "8", "-threads", "1",
            "-f", "image2pipe", "pipe:1",
        ],
        capture_output=True,
        check=True,
        timeout=90,
    )
    data = result.stdout
    frames = []
    offset = 0
    while offset < len(data):
        marker = data.find(b"\xff\xd9", offset + 2)
        if data[offset:offset + 2] != b"\xff\xd8" or marker < 0:
            raise ValueError(f"Invalid JPEG preview frame: {source}")
        end = marker + 2
        frames.append(data[offset:end])
        offset = end

    lead = re.search(rb"black_start:([0-9.]+) black_end:([0-9.]+)", result.stderr)
    first = 0
    if lead and float(lead[1]) <= 0.04:
        first = min(30, round(float(lead[2]) * 25 + 0.5))
    frames = frames[first:]
    if not frames or len(frames) > 140 or any(len(frame) > 128 * 1024 for frame in frames):
        raise ValueError(f"Invalid preview duration or size: {source}")

    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("wb") as stream:
        stream.write(struct.pack("<4sII", b"MBP1", first, len(frames)))
        for frame in frames:
            stream.write(struct.pack("<I", len(frame)))
            stream.write(frame)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source")
    parser.add_argument("output", type=Path)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    args = parser.parse_args()
    prepare(args.ffmpeg, args.source, args.output)
