#!/usr/bin/env python3
"""Check the actual NAT functions with simulated NVRAM and kernel writes."""
import argparse
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BASE = "ba476c59af131d1d2c7764b7610333764e010e08"
parser = argparse.ArgumentParser()
parser.add_argument("--baseline", action="store_true")
args = parser.parse_args()


def source(path):
    if args.baseline:
        return subprocess.check_output(["git", "show", f"{BASE}:{path}"],
                                       cwd=ROOT, text=True)
    return (ROOT / path).read_text()


def function(text, name, next_marker):
    match = re.search(r"^(?:int|void) " + name + r"\([^\n]*\)\n\{", text, re.M)
    assert match, name
    end = text.index(next_marker, match.end())
    result = text[match.start():end].rstrip()
    assert result.endswith("}"), name
    return result


services = source("release/src/router/rc/services.c")
common = source("release/src/router/rc/common.c")
functions = "\n\n".join([
    function(common, "setup_udp_timeout", "\nint scan_icmp_unreplied_conntrack"),
    function(services, "stop_nat_rules", "\n#ifdef RTCONFIG_TOAD"),
    function(services, "start_nat_rules", "\nint stop_nat_rules"),
])
fixture = (Path(__file__).parent / "test.c").read_text()
assert fixture.count("/* SOURCE_FUNCTIONS */") == 1
program = fixture.replace("/* SOURCE_FUNCTIONS */", functions)
compiler = shlex.split(os.environ.get("CC", "cc"))
flags = shlex.split(os.environ.get("CFLAGS", "-O2"))
platforms = {
    "broadcom": ["RTCONFIG_BCMARM"],
    "qca": ["RTCONFIG_QCA"],
    "ralink": ["RTCONFIG_RALINK"],
    "repeater": ["RTCONFIG_WIRELESSREPEATER"],
    "territory": ["RTAX58U"],
}
with tempfile.TemporaryDirectory(prefix="nat-timeout-") as directory:
    path = Path(directory)
    (path / "test.c").write_text(program)
    for platform, defines in platforms.items():
        command = [*compiler, "-std=c99", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra",
                   "-Werror", *flags, *["-D" + name for name in defines]]
        if args.baseline:
            command.append("-DEXPECT_BASELINE")
        subprocess.run([*command, str(path / "test.c"), "-o", str(path / "test")],
                       check=True)
        subprocess.run([str(path / "test")], check=True)
        print("PASS:", platform, "baseline" if args.baseline else "patched", flush=True)
