"""Check game markup that msgfmt does not validate."""
import gettext
import re
import sys

colour = re.compile(r"\[colour='[^']+'\]")
with open(sys.argv[1], 'rb') as stream:
    catalog = gettext.GNUTranslations(stream)

# gettext stores plural entries separately. Their formats are checked by msgfmt.
for key, value in catalog._catalog.items():
    if not isinstance(key, str) or not key:
        continue
    source = key.rpartition('\x04')[-1]
    if colour.findall(source) != colour.findall(value):
        sys.exit(f"{sys.argv[2]}: colour tags differ for {source[:80]!r}")
