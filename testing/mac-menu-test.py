"""Exercise the Mac menus with a terminal, without running a build."""
import os
from pathlib import Path
import pty
import subprocess

root = Path(__file__).resolve().parents[1]
env = os.environ.copy()
env.pop("GITHUB_ACTIONS", None)
env.pop("TSC_MAC_ARCH", None)


def select(action, keys, **settings):
    master, slave = pty.openpty()
    try:
        os.write(master, (keys + "\n").encode())
        return subprocess.check_output(
            ["bash", "-c", 'source ./mac-architecture.sh; choose_mac_architecture "$1"; echo "result=$TSC_MAC_ARCH"', "test", action],
            cwd=root, env={**env, **settings}, stdin=slave, stderr=subprocess.STDOUT,
            timeout=5, text=True)
    finally:
        os.close(master)
        os.close(slave)


for menu in ("Build", "Run"):
    assert select(menu, "1").endswith("result=amd64\n")
    assert select(menu, "2").endswith("result=arm64\n")
    assert "result=" not in select(menu, "q")
    assert select(menu, "q", TSC_MAC_ARCH="arm64") == "result=arm64\n"
assert select("Build", "3").endswith("result=both\n")
retry = select("Run", "3\n2")
assert "Both" not in retry and retry.endswith("result=arm64\n")
