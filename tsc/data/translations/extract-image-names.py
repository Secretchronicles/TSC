"""Extract editor image labels for the gettext template."""

import json
import re
from collections import defaultdict
from pathlib import Path


names = defaultdict(list)
for path in sorted(Path("../pixmaps").rglob("*.settings")):
    with path.open(encoding="utf-8") as settings:
        for line_number, line in enumerate(settings, 1):
            # The image settings parser accepts a single token after "name".
            match = re.fullmatch(r"[ \t]*name[ \t]([^ \t\r\n]+)[ \t]*", line.rstrip("\r\n"))
            if match:
                name = match[1].replace("_", " ")
                names[name].append(f"{path.as_posix()}:{line_number}")

for name, locations in sorted(names.items()):
    print()
    for location in locations:
        print(f"#: {location}")
    print('msgctxt "image name"')
    print(f"msgid {json.dumps(name, ensure_ascii=False)}")
    print('msgstr ""')
