import argparse
from pathlib import Path

from PIL import Image, ImageDraw


def main():
    parser = argparse.ArgumentParser(description='Make a numbered image strip for visual QA; original captures stay unchanged.')
    parser.add_argument('run', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--start', type=int, required=True)
    parser.add_argument('--count', type=int, default=12)
    parser.add_argument('--stride', type=int, default=1)
    parser.add_argument('--crop', type=int, nargs=4, metavar=('X', 'Y', 'WIDTH', 'HEIGHT'))
    args = parser.parse_args()
    if args.start < 0 or not 1 <= args.count <= 48 or args.stride < 1 or args.output.exists():
        parser.error('Invalid frame range or output already exists')
    tiles = []
    for i in range(args.start, args.start + args.count * args.stride, args.stride):
        with Image.open(args.run / 'game' / f'{i:04d}.png') as source:
            image = source.convert('RGB')
            if args.crop:
                x, y, width, height = args.crop
                if min(x, y) < 0 or min(width, height) <= 0 or x + width > image.width or y + height > image.height:
                    parser.error('Crop is outside the image')
                image = image.crop((x, y, x + width, y + height))
            image.thumbnail((500, 300))
            tile = Image.new('RGB', (max(160, image.width + 20), image.height + 40), '#181b20')
            tile.paste(image, (10, 25))
            ImageDraw.Draw(tile).text((10, 6), f'frame {i}', fill='white')
            tiles.append(tile)
    columns = min(4, len(tiles))
    cell_width = max(tile.width for tile in tiles)
    cell_height = max(tile.height for tile in tiles)
    result = Image.new('RGB', (columns * cell_width, ((len(tiles) + columns - 1) // columns) * cell_height), '#181b20')
    for i, tile in enumerate(tiles):
        result.paste(tile, ((i % columns) * cell_width, (i // columns) * cell_height))
    with args.output.open('xb') as output:
        result.save(output, format='PNG')
    print(str(args.output.resolve()))


if __name__ == '__main__':
    main()
