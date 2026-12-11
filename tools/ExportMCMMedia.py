"""Export decorative MCM MovieClips as loose DMUI media with portable FFDec."""
import argparse
import csv
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def export_media(jar, library, output):
    if output.exists():
        raise ValueError(f"Choose a new output directory: {output}")
    with tempfile.TemporaryDirectory(prefix="mcm-media-") as temporary:
        root = Path(temporary)

        def export(kind, folder, *options):
            subprocess.run(["java", "-Djava.awt.headless=true", "-jar", str(jar),
                            *options, "-export", kind, str(folder), str(library)], check=True)

        export("symbolClass", root / "names")
        with (root / "names/symbols.csv").open(encoding="utf-8-sig") as source:
            names = {int(key): name for key, name in csv.reader(source, delimiter=";")}
        if not names:
            raise ValueError("No exported classes in this SWF")
        ids = ",".join(map(str, names))
        export("sprite", root / "png", "-selectid", ids, "-format", "sprite:png")
        media = root / "DMUI"
        media.mkdir()
        animated = {}
        for folder in (root / "png").glob("DefineSprite_*"):
            match = re.match(r"DefineSprite_(\d+)(?:_|$)", folder.name)
            if not match or int(match[1]) not in names:
                continue
            key = int(match[1])
            name = names[key]
            if (not name or Path(name).name != name or name.endswith((".", " "))
                    or re.search(r'[<>:"/\\|?*\x00-\x1f]', name)):
                raise ValueError(f"Invalid symbol filename: {name!r}")
            frames = list(folder.glob("*.png"))
            if len(frames) == 1:
                shutil.copyfile(frames[0], media / (name + ".png"))
            elif frames:
                animated[key] = (folder.name, name)
        if animated:
            export("sprite", root / "gif", "-selectid", ",".join(map(str, animated)),
                   "-format", "sprite:gif")
            for folder, name in animated.values():
                shutil.copyfile(root / "gif" / folder / "frames.gif", media / (name + ".gif"))
        if not any(media.iterdir()):
            raise ValueError("No renderable exported sprites")
        shutil.copytree(media, output)
        print(f"Exported {len(list(media.iterdir()))} symbols ({len(animated)} animated) to {output}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ffdec_jar", type=Path)
    parser.add_argument("lib_swf", type=Path)
    parser.add_argument("output", type=Path, help="New DMUI folder beside lib.swf, or in an override mod")
    args = parser.parse_args()
    export_media(args.ffdec_jar, args.lib_swf, args.output)
