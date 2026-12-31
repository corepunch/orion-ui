#!/usr/bin/env python3
"""Stage optional Pencil Test coloring projects outside the source checkout."""
import os
from pathlib import Path
import shutil
import sys

EXAMPLES = (
    "bouncing-ball.ptf", "rabbit-door.ptf", "expressive-man.ptf",
    "man-and-rabbit.ptf", "gremlin-alarm.ptf", "moon-moth.ptf",
)
RETIRED_PREVIEWS = ("crab-cymbal.gif", "gargoyle-yawn.gif", "gravity-glove.gif")


def stage_examples(variant_share):
    """Populate only the reserved output directory from a complete pack.

    With no configured pack, remove stale examples from an earlier build.
    Validate the source before touching the destination. Copy bytes, not xattrs.
    """
    destination = Path(variant_share) / "examples"
    configured = os.environ.get("PENCILTEST_EXAMPLE_DIR")
    source = Path(configured).expanduser().resolve() if configured else None
    if destination.is_symlink():
        raise ValueError(f"Refusing symlinked example staging directory: {destination}")
    if source:
        target = destination.resolve()
        if source == target or target in source.parents or source in target.parents:
            raise ValueError("PENCILTEST_EXAMPLE_DIR must be separate from staged examples")
        missing = [name for name in EXAMPLES if not (source / name).is_file()]
        if missing:
            raise ValueError(f"Incomplete PENCILTEST_EXAMPLE_DIR: {source}; missing {', '.join(missing)}")
    if destination.is_dir():
        # Keep active GIF previews and remove any leftovers from the old catalog.
        for path in destination.iterdir():
            if path.name.lower().endswith((".ptf", ".ptf.gz")) or path.name in RETIRED_PREVIEWS:
                path.unlink()
    destination.mkdir(parents=True, exist_ok=True)
    if source:
        for name in EXAMPLES:
            shutil.copyfile(source / name, destination / name)
    # A new empty index also hides stale files from older in-place installs
    # (Android's private asset copy is incremental).
    (destination / "index.txt").write_text(
        "\n".join(EXAMPLES) + "\n" if source else "", encoding="utf-8"
    )


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: penciltest_examples.py VARIANT_SHARE")
    try:
        stage_examples(sys.argv[1])
    except (OSError, ValueError) as error:
        raise SystemExit(str(error))
