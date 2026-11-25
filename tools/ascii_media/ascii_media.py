import argparse
from math import isfinite
from pathlib import Path
from time import monotonic, sleep

import cv2
from PIL import Image, ImageOps, UnidentifiedImageError
from rich.color import Color
from rich.console import Console
from rich.live import Live
from rich.style import Style
from rich.text import Text


# Sparse marks for dark pixels, dense marks for bright pixels.
RAMP = " .:-=+*#%@"


def load_photo(path):
    try:
        with Image.open(path) as source:
            image = ImageOps.exif_transpose(source).convert("RGBA")
    except UnidentifiedImageError:
        return None

    rgb = Image.new("RGB", image.size)
    rgb.paste(image, mask=image.getchannel("A"))
    return rgb


def render_frame(image, console, fit, *, live=False):
    width, height = image.size
    if fit or console.is_terminal:
        columns, rows = console.size
        rows = max(1, rows - 1)  # Leave a line for the prompt or live redraw.
        if fit:
            # A typical terminal cell is about twice as tall as it is wide.
            scale = min(1, columns / width, 2 * rows / height)
            size = max(1, int(width * scale)), max(1, int(height * scale / 2))
            image = image.resize(size, Image.Resampling.LANCZOS)
            width, height = image.size
        elif width > columns or (live and height > rows):
            raise ValueError(f"{width} x {height} pixels exceed the terminal area. Try --fit.")

    art = Text(no_wrap=True, overflow="crop")
    rgb = image.tobytes()
    luminance = image.convert("L").tobytes()
    for row in range(height):
        if row:
            art.append("\n")
        for pixel in range(row * width, (row + 1) * width):
            shade = round(luminance[pixel] * (len(RAMP) - 1) / 255)
            char = RAMP[shade]
            red, green, blue = rgb[3 * pixel : 3 * pixel + 3]
            art.append(char, Style(color=Color.from_rgb(red, green, blue)))
    return art


def play_video(path, console, fit):
    capture = cv2.VideoCapture(str(path))
    try:
        readable, frame = capture.read()
        if not readable:
            raise ValueError("Could not read the file as a photo or video.")
        if not console.is_terminal:
            raise ValueError("Video playback requires an interactive terminal.")

        fps = capture.get(cv2.CAP_PROP_FPS)
        interval = 1 / fps if isfinite(fps) and fps > 0 else 1 / 24
        with Live(console=console, auto_refresh=False, vertical_overflow="crop") as live:
            next_frame_time = monotonic()
            while readable:
                image = Image.fromarray(cv2.cvtColor(frame, cv2.COLOR_BGR2RGB))
                art = render_frame(image, console, fit, live=True)
                sleep(max(0, next_frame_time - monotonic()))
                live.update(art, refresh=True)
                next_frame_time = max(next_frame_time + interval, monotonic())
                readable, frame = capture.read()
    finally:
        capture.release()


def main():
    parser = argparse.ArgumentParser(description="View a photo or video as colored ASCII art.")
    parser.add_argument("path", type=Path, help="path to a local image or video file")
    parser.add_argument("--fit", action="store_true", help="fit the art to the terminal window")
    args = parser.parse_args()
    if not args.path.is_file():
        parser.error(f"file not found: {args.path}")

    console = Console()
    try:
        photo = load_photo(args.path)
        if photo is None:
            play_video(args.path, console, args.fit)
        else:
            console.print(render_frame(photo, console, args.fit), soft_wrap=True)
    except KeyboardInterrupt:
        return 130
    except (OSError, ValueError, Image.DecompressionBombError, cv2.error) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
