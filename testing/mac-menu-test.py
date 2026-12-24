"""Exercise the Mac menus with a terminal, without running a build."""
import os
from pathlib import Path
import pty
import subprocess

root = Path(__file__).resolve().parents[1]
env = os.environ.copy()
env.pop("GITHUB_ACTIONS", None)
env.pop("TSC_MAC_ARCH", None)


def select(action, keys, *args):
    master, slave = pty.openpty()
    try:
        os.write(master, (keys + "\n").encode())
        return subprocess.check_output(
            ["bash", "-c", 'source ./scripts/mac-architecture.sh; choose_mac_architecture "$@"; echo "result=$TSC_MAC_ARCH"', "test", action, *args],
            cwd=root, env=dict(env, GITHUB_ACTIONS="true", TSC_MAC_ARCH="both"), stdin=slave, stderr=subprocess.STDOUT,
            timeout=5, text=True)
    finally:
        os.close(master)
        os.close(slave)


for menu in ("Build", "Run"):
    assert select(menu, "1").endswith("result=amd64\n")
    assert select(menu, "2").endswith("result=arm64\n")
    assert "result=" not in select(menu, "q")
    assert select(menu, "q", "--arch", "arm64") == "result=arm64\n"
assert select("Build", "3").endswith("result=both\n")
retry = select("Run", "3\n2")
assert "Both" not in retry and retry.endswith("result=arm64\n")
assert select("Build", "q", "--arch", "both") == "result=both\n"
assert select("Run", "q", "--amd64") == "result=amd64\n"

run_menu = select("Run", "q")
assert '"trace trap"' in run_menu and "closing some apps to free up RAM" in run_menu
assert "If that does not help, reboot and start TSC." in run_menu
assert "trace trap" not in select("Build", "q")
