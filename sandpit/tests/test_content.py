#!/usr/bin/env python3
# The content-fit gate (docs/reference/LOOK.md, the lint): every string sandpit
# declares in docs/content.json is rendered in its box by the real console font, and
# an overflow fails. The chip labels are static, so a font or layout change that
# would clip one on the watch breaks this loudly instead.
#
#   python games/sandpit/tests/test_content.py
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "textfit_check.py"), "sandpit"],
                   capture_output=True, text=True)
sys.stdout.write(r.stdout)
sys.stderr.write(r.stderr)
sys.exit(r.returncode)
