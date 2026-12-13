"""Render the editable Magic Box OS SVGs to receiver MPEG-2/PNG assets.

This is a host tool, never part of the receiver's C++ runtime.
Requires rsvg-convert and ffmpeg (or the imageio-ffmpeg host package).
"""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ffmpeg')
    args = parser.parse_args()
    ffmpeg = args.ffmpeg or shutil.which('ffmpeg')
    if not ffmpeg:
        import imageio_ffmpeg
        ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
    rasterizer = shutil.which('rsvg-convert')
    if not rasterizer:
        raise SystemExit('rsvg-convert is required')
    with tempfile.TemporaryDirectory(prefix='magicbox-branding-') as temporary:
        radio = Path(temporary) / 'radio.png'
        subprocess.run([rasterizer, '-o', str(radio), str(ROOT / 'enigma2/data/magicbox-radio.svg')], check=True)
        subprocess.run([ffmpeg, '-v', 'error', '-i', str(radio), '-frames:v', '1',
                        '-c:v', 'mpeg2video', '-pix_fmt', 'yuv420p', '-r', '25',
                        '-q:v', '2', '-g', '1', '-bf', '0', '-threads', '1',
                        '-f', 'mpeg2video', '-y', str(ROOT / 'enigma2/data/radio.mvi')], check=True)
    logo = ROOT / 'enigma2/data/skin_default/icons/magicbox-logo.png'
    subprocess.run([rasterizer, '-o', str(logo), str(logo.with_suffix('.svg'))], check=True)
    screensaver = ROOT / 'enigma2/data/skin_default/screensaverpicture.png'
    subprocess.run([rasterizer, '-o', str(screensaver), str(logo.with_suffix('.svg'))], check=True)
    picon = ROOT / 'enigma2/data/skin_default/picon_default.png'
    subprocess.run([rasterizer, '-o', str(picon), str(picon.with_name('magicbox-picon.svg'))], check=True)
    files = [ROOT / 'enigma2/data/radio.mvi', logo, screensaver, picon]
    overscan = ROOT / 'enigma2/data/skin_default/magicbox-overscan.svg'
    for width, height in ((1280, 720), (1920, 1080)):
        output = overscan.with_name('overscan%dx%d.png' % (width, height))
        subprocess.run([rasterizer, '-w', str(width), '-h', str(height), '-o', str(output), str(overscan)], check=True)
        files.append(output)
    assets = {
        '/usr/share/enigma2/radio.mvi': ROOT / 'enigma2/data/radio.mvi',
        '/usr/share/enigma2/black.mvi': ROOT / 'enigma2/data/black.mvi',
        '/usr/share/enigma2/skin_default/icons/magicbox-logo.png': logo,
        '/usr/share/enigma2/skin_default/screensaverpicture.png': screensaver,
        '/usr/share/enigma2/skin_default/picon_default.png': picon,
        '/usr/share/bootlogo.mvi': ROOT / 'meta-magicbox/recipes-magicbox/bootlogo/files/bootlogo.mvi',
    }
    for width, height in ((1280, 720), (1920, 1080)):
        path = overscan.with_name('overscan%dx%d.png' % (width, height))
        assets['/usr/share/enigma2/skin_default/' + path.name] = path
    manifest = {'display_name': 'Magic Box OS', 'assets': {
        name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in assets.items()}}
    (ROOT / 'meta-magicbox/conf/branding.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(json.dumps({str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in files}, indent=2))


if __name__ == '__main__':
    main()
