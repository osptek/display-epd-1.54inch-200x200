"""Exercise the real display and application code with a simulated panel."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
cc = os.environ.get("CC", "gcc")
flags = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-Itests/host",
         "-Icomponents/bw154", "-Icomponents/bw154/include", "-Imain"]
cases = {"cycle": ["main/main.c", "main/test_card.c"]}
with tempfile.TemporaryDirectory(prefix="bw154-") as tmp:
    for name, sources in cases.items():
        exe = Path(tmp) / (name + ".exe" if os.name == "nt" else name)
        subprocess.run([cc, *flags, f"tests/{name}.c", "components/bw154/jd79660.c",
                        *sources, "-o", exe], cwd=root, check=True)
        subprocess.run([exe], cwd=root, check=True, timeout=10)
