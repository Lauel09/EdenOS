# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Select the shared Denim compiler for tests through tools/lib/denim.sh."""

import os
import shutil
import subprocess
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
DENIM_SH = os.path.join(REPO, "tools", "lib", "denim.sh")


def denim_compiler(env_var=None):
    env = os.environ.copy()
    if env_var:
        override = env.pop(env_var, None)
        if override:
            path = shutil.which(override)
            if path:
                env["DENIM"] = path
            elif os.path.exists(override):
                env["DENIM"] = override
            else:
                raise RuntimeError("%s compiler not found: %s" % (env_var, override))
    result = subprocess.run(["sh", DENIM_SH], env=env, capture_output=True, text=True)
    if result.returncode != 0:
        msg = (result.stderr or result.stdout).strip()
        if "denim compiler not found" in msg:
            raise unittest.SkipTest(msg)
        raise RuntimeError(msg or "denim compiler check failed")
    return result.stdout.strip()
