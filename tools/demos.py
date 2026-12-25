#!/usr/bin/env python3
"""Builds tools/demos.cpp with the SDK's zig and renders the demos into build/demos/."""
import os
import subprocess

from run_tests import PROJ, compiler

out = os.path.join(PROJ, "build", "demos")
os.makedirs(out, exist_ok=True)
exe = os.path.join(PROJ, "build", "demos.exe" if os.name == "nt" else "demos_bin")
subprocess.check_call(compiler() + ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + os.path.join(PROJ, "src"),
                                    os.path.join(PROJ, "tools", "demos.cpp"), "-o", exe])
subprocess.check_call([exe, out.replace("\\", "/")])
