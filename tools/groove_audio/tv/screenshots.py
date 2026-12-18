"""Lay out unaltered 16:9 TV captures and check the preview-first store order."""
import argparse
import subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

CAPTIONS = {
    'en-US': ('Make music with your remote', 'Hear each riff before you place it'),
    'de-DE': ('Mach Musik mit der Fernbedienung', 'Hör dir die Riffs vor dem Einfügen an'),
    'es-ES': ('Crea música con el mando', 'Escucha cada riff antes de añadirlo'),
    'fr-FR': ('Composez avec la télécommande', 'Écoutez chaque riff avant de le placer'),
    'it': ('Crea musica con il telecomando', 'Ascolta ogni riff prima di inserirlo'),
    'pt-BR': ('Crie música com o controle remoto', 'Ouça cada riff antes de adicioná-lo'),
    'ru': ('Создавайте музыку с пульта', 'Слушайте риффы перед вставкой'),
}


def layout(source, title):
    assert source.size == (1920, 1080)
    canvas = Image.new('RGB', source.size, '#081438')
    draw = ImageDraw.Draw(canvas)
    for size in range(94, 75, -2):
        font = ImageFont.truetype('/System/Library/Fonts/Avenir Next.ttc', size, index=0)
        if draw.textlength(title, font=font) < 1780:
            break
    box = draw.textbbox((960, 72), title, font=font, anchor='mm')
    assert box[0] >= 64 and box[2] <= 1856 and box[1] > 4 and box[3] < 139
    draw.text((960, 72), title, font=font, anchor='mm', fill='#f8fbff')
    draw.rectangle((125, 141, 1794, 1080), fill='#6eb6ed')
    canvas.paste(source.resize((1664, 936), Image.Resampling.LANCZOS), (128, 144))
    return canvas


def render(root, ffmpeg):
    sheet = Image.new('RGB', (4 * 324, len(CAPTIONS) * 211), '#06102a')
    draw = ImageDraw.Draw(sheet)
    for row, (locale, (overview, browse)) in enumerate(CAPTIONS.items()):
        folder = root / locale
        target = folder / 'screenshots'
        target.mkdir(exist_ok=True)
        for filename, source, title in [('01-remote', 'overview', overview), ('02-paste', 'paste', ''),
                                        ('03-audition', 'browse', browse)]:
            with Image.open(folder / (source + '.png')) as frame:
                assert frame.size == (1920, 1080)
                final = layout(frame, title) if title else frame.convert('RGB')
                final.save(target / (filename + '.png'))
        poster = folder / 'poster.png'
        subprocess.run([ffmpeg, '-v', 'error', '-y', '-ss', '5.033333', '-i', str(folder / f'Jamsheet-{locale}.mp4'),
                        '-frames:v', '1', str(poster)], check=True)
        for col, path in enumerate([poster, *sorted(target.glob('*.png'))]):
            with Image.open(path) as frame:
                sheet.paste(frame.resize((320, 180), Image.Resampling.LANCZOS), (324 * col, 211 * row + 26))
            label = (locale + '    Preview') if not col else path.stem
            draw.text((324 * col + 6, 211 * row + 4), label, fill='#dfeeff',
                      font=ImageFont.truetype('/System/Library/Fonts/Helvetica.ttc', 16))
    sheet.save(root / 'Jamsheet-TV.jpg', quality=95, subsampling=0)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path)
    parser.add_argument('--ffmpeg', default='ffmpeg')
    args = parser.parse_args()
    render(args.root, args.ffmpeg)
