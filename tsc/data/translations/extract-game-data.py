"""Extract messages for bundled campaigns, worlds, and window layouts."""

from collections import defaultdict
import json
from pathlib import Path
import xml.etree.ElementTree as ET


def write_messages(path, container, contexts):
    root = ET.parse(path).getroot()
    for element in root.iter():
        if element.tag.lower() != container:
            continue
        for prop in element:
            if prop.tag.lower() != "property":
                continue
            attributes = {key.lower(): value for key, value in prop.attrib.items()}
            context = contexts.get(attributes["name"])
            text = attributes["value"]
            if context and text:
                print(f'\n#: {path.as_posix()}')
                print(f'msgctxt "{context}"')
                print(f'msgid {json.dumps(text, ensure_ascii=False)}')
                print('msgstr ""')


for path in sorted(Path("../campaigns").glob("*.tsccpn")):
    write_messages(path, "information", {"name": "campaign name", "description": "campaign description"})
for path in sorted(Path("../worlds").glob("*.xml")):
    write_messages(path, "description", {"name": "world name"})


layout_text = defaultdict(list)
for path in sorted(Path("../gui/layouts").rglob("*.layout")):
    for prop in ET.parse(path).iter("Property"):
        value = prop.get("value", "")
        if prop.get("name") not in {"Text", "TooltipText"} or not value:
            continue
        if value.startswith(("#", "[", "http", "_")) or value in {"Y", "Z", "00", "01>>", "lvl_1"}:
            continue
        layout_text[value].append(path)

for value, paths in sorted(layout_text.items()):
    print("\n#: " + " ".join(path.as_posix() for path in sorted(set(paths))))
    print(f"msgid {json.dumps(value, ensure_ascii=False)}")
    print('msgstr ""')
