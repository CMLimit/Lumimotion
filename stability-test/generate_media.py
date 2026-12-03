"""Generate the synthetic files for the LumiMotion stability scenario."""

import json
from pathlib import Path
import subprocess


def ffmpeg(output, *arguments):
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", *arguments, str(output)],
        check=True,
    )


def main():
    media = Path(__file__).resolve().parent / "media"
    media.mkdir(exist_ok=True)
    ffmpeg(media / "alpha.png", "-f", "lavfi", "-i",
           "color=0x42bcb2@0.55:s=640x360,format=rgba,drawbox=x=105:y=55:w=280:h=155:color=white:t=4",
           "-frames:v", "1")
    for extension in ("jpg", "jpeg", "bmp", "webp", "gif", "tif", "tiff"):
        ffmpeg(media / f"palette.{extension}", "-f", "lavfi", "-i", "testsrc2=s=480x270",
               "-frames:v", "1", "-q:v", "3")
    ffmpeg(media / "badge.ico", "-f", "lavfi", "-i", "testsrc2=s=64x64",
           "-frames:v", "1", "-pix_fmt", "bgra")
    (media / "paths.svg").write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" width="480" height="360" viewBox="0 0 480 360">'
        '<path d="M20 320 Q240 -230 460 320 Z" fill="#f1be66" stroke="#135d62" stroke-width="12"/>'
        '<circle cx="270" cy="192" r="45" fill="#7c72d2" opacity=".75"/></svg>\n',
        encoding="utf-8",
    )
    ffmpeg(media / "landscape.mp4", "-f", "lavfi", "-i", "testsrc2=s=1920x1080:r=30",
           "-f", "lavfi", "-i", "sine=f=550:r=48000", "-t", "30",
           "-c:v", "libx264", "-preset", "veryfast", "-crf", "23", "-pix_fmt", "yuv420p",
           "-c:a", "aac", "-movflags", "+faststart")
    ffmpeg(media / "portrait.mov", "-f", "lavfi", "-i", "testsrc2=s=720x1280:r=24",
           "-t", "29", "-c:v", "libx264", "-preset", "veryfast", "-crf", "23",
           "-pix_fmt", "yuv420p", "-movflags", "+faststart")
    for extension, codec, frequency in (("wav", "pcm_s16le", 330), ("mp3", "libmp3lame", 440),
                                         ("m4a", "aac", 660)):
        ffmpeg(media / f"tone.{extension}", "-f", "lavfi", "-i", f"sine=f={frequency}:r=48000",
               "-t", "28", "-ac", "2", "-c:a", codec)
    manifest = []
    for file in sorted(item for item in media.iterdir() if item.suffix != ".json"):
        entry = {"name": file.name, "bytes": file.stat().st_size}
        if file.suffix != ".svg":
            result = subprocess.run(
                ["ffprobe", "-v", "error", "-show_entries",
                 "stream=codec_name,codec_type,width,height,sample_rate:format=duration",
                 "-of", "json", str(file)], check=True, capture_output=True, text=True,
            )
            entry.update(json.loads(result.stdout))
        manifest.append(entry)
    (media / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
