"""Compare the active TSC catalog with GNU gettext for all shipped translations."""
import gettext
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(dir=os.environ["TMPDIR"], prefix="tsc-catalog-") as tmp:
    scratch = Path(tmp)
    source = scratch / "catalog.cpp"
    source.write_text(r'''
#include "core/translation_catalog.hpp"
#include <cassert>
#include <iostream>

int main(int argc, char** argv) {
    auto& catalog = TSC::Active_Catalog();
    for (int i = 1; i < argc; ++i) {
        const std::string code = argv[i];
        assert(catalog.Load(code + ".mo", code));
        std::string key;
        while (std::getline(std::cin, key, '\0') && !key.empty()) {
            const auto split = key.find('\004');
            if (split == key.npos)
                std::cout << TSC::Translate(key.c_str()) << '\0';
            else
                std::cout << TSC::Translate_Context(key.substr(0, split).c_str(), key.c_str() + split + 1) << '\0';
        }
        for (int n = 0; n <= 120; ++n)
            std::cout << catalog.Plural("Change selected sprite's image",
                "Change selected %d sprites' images", n) << '\0';
        catalog.Clear();
        assert(std::string(TSC::Translate("Options")) == "Options");
    }
    assert(catalog.Load("fi_FI.mo", "fi_FI"));
    assert(!catalog.Load("broken.mo", "de"));
    assert(std::string(TSC::Translate("Options")) == "Options");
    assert(!catalog.Load("absent.mo", "fr"));
}
''')
    exe = scratch / "catalog"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-I", root / "tsc/src",
                    source, "-o", exe], check=True)
    codes, keys, expected = [], bytearray(), bytearray()
    for po in sorted((root / "tsc/data/translations").glob("*.po")):
        codes.append(po.stem)
        mo = scratch / (po.stem + ".mo")
        subprocess.run(["msgfmt", "--check", "-o", mo, po], check=True)
        with mo.open("rb") as stream:
            translations = gettext.GNUTranslations(stream)
        for key, value in translations._catalog.items():
            if isinstance(key, str) and key:
                keys.extend(key.encode() + b"\0")
                expected.extend(value.encode() + b"\0")
        keys.append(0)
        for n in range(121):
            value = translations.ngettext("Change selected sprite's image",
                                          "Change selected %d sprites' images", n)
            expected.extend(value.encode() + b"\0")
    (scratch / "broken.mo").write_bytes((scratch / "fi_FI.mo").read_bytes()[:64])
    actual = subprocess.check_output([exe, *codes], input=keys, cwd=scratch)
    assert actual == expected
    print(f"{len(codes)} catalogs, {expected.count(0)} translation and plural checks passed")
