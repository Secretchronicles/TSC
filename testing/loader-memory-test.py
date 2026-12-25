"""Run TSC's real XML loaders repeatedly using a local Unix Makefiles build."""
from pathlib import Path
import os
import shlex
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else root / "tsc/build"
target = build / "CMakeFiles/tsc.dir"
flags = []
for line in (target / "flags.make").read_text().splitlines():
    key, _, value = line.partition(" = ")
    if key in ("CXX_FLAGS", "CXX_INCLUDES", "CXX_DEFINES"):
        flags.extend(shlex.split(value))

# Reuse the game's globals, dependencies and generated configuration, but
# replace the entry point so this test never starts a window or audio device.
link = shlex.split((target / "link.txt").read_text())
with tempfile.TemporaryDirectory(dir=os.environ["TMPDIR"], prefix="tsc-loaders-") as tmp:
    scratch = Path(tmp)
    source = scratch / "test.cpp"
    source.write_text(r'''
#define main tsc_game_main
#include "core/main.cpp"
#undef main
#include "campaign/campaign_loader.hpp"
#include "user/preferences_loader.hpp"
#include "video/img_set.hpp"
#include <cassert>

// Cleanup must be safe even when the sprite implementation is gone.
struct TestImages : TSC::ImageSet {
    ~TestImages() override {
        Clear_Images();
        assert(m_curr_img == -1 && m_images.empty() && m_named_ranges.empty());
    }
    void Set_Image_Set_Image(TSC::GLSurface*, bool) override {
        assert(false && "Unexpected image callback during cleanup");
    }
};

void test_image_cleanup() {
    TSC::Framerate timer;
    TSC::pFramerate = &timer;
    {
        TestImages images;
        images.Add_Image(nullptr);
        images.m_curr_img = 0;
        images.m_named_ranges["walk"] = {0, 0};
    }
    TSC::pFramerate = nullptr;
}

template<class Loader>
void reject_incomplete_xml() {
    Loader parser;
    try {
        parser.parse_memory("<document><property name='name' value='test'/>");
    } catch (const std::exception&) {
        return;
    }
    assert(false && "Incomplete XML accepted");
}

int main() {
    test_image_cleanup();
    for (int i = 0; i < 100; ++i) {
        reject_incomplete_xml<TSC::CampaignLoader>();
        reject_incomplete_xml<TSC::PreferencesLoader>();
        TSC::CampaignLoader campaign;
        TSC::PreferencesLoader preferences;
        campaign.parse_memory("<campaign/>");
        preferences.parse_memory("<preferences/>");
        std::unique_ptr<TSC::Campaign> c(campaign.Release_Campaign());
        std::unique_ptr<TSC::Preferences> p(preferences.Release_Preferences());
        assert(c && p && !campaign.Release_Campaign() && !preferences.Release_Preferences());
    }
}
''')
    obj = scratch / "test.o"
    exe = scratch / "test"
    subprocess.run([link[0], *flags, "-UNDEBUG", "-I", str(root / "tsc/src"), "-c",
                    str(source), "-o", str(obj)], cwd=build, check=True)
    link[link.index("CMakeFiles/tsc.dir/src/core/main.cpp.o")] = str(obj)
    link[link.index("-o") + 1] = str(exe)
    subprocess.run(link, cwd=build, check=True)
    subprocess.run([*shlex.split(os.environ.get("LEAK_CHECK", "leaks --atExit --" if sys.platform == "darwin" else "")), str(exe)], cwd=tmp, check=True)
