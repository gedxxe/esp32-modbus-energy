"""Install the pinned Core in the managed environment used by SDK child builds."""
from pathlib import Path
import os
import shlex
import subprocess
import venv

root = Path(__file__).resolve().parent.parent
requirements = root / "requirements-dev.txt"
pin = next(
    line.strip() for line in requirements.read_text(encoding="utf-8").splitlines()
    if line.startswith("pioarduino==")
)
expected_version = pin.split("==", 1)[1]
core = Path(os.environ.get("PLATFORMIO_CORE_DIR") or Path.home() / ".platformio")
python = core / "penv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
if not python.exists():
    venv.EnvBuilder(with_pip=True).create(core / "penv")

# Both distributions install the platformio module. Keep only the pinned provider.
pip = [str(python), "-m", "pip"]
old = subprocess.run([*pip, "show", "platformio"], capture_output=True)
if old.returncode == 0:
    raise SystemExit("A PlatformIO Core is already installed here. Preserve it and set PLATFORMIO_CORE_DIR to a separate directory for this project's pioarduino Core.")
provider = subprocess.run([*pip, "show", "pioarduino"], capture_output=True, text=True)
if provider.returncode == 0 and f"Version: {expected_version}" not in provider.stdout.splitlines():
    raise SystemExit("A different pioarduino Core is already installed here. Preserve it and set PLATFORMIO_CORE_DIR to a separate directory for this project.")

verify_core = [
    str(python), "-c",
    "import sys, platformio; sys.exit(int("
    "platformio.__version__ != sys.argv[1] or platformio.__title__ != 'pioarduino'))",
    expected_version,
]
installed = subprocess.run(verify_core, capture_output=True)
if installed.returncode == 0 and subprocess.run([*pip, "check"], capture_output=True).returncode == 0:
    print("Pinned Core and dependencies are already installed; keeping the existing environment.")
else:
    subprocess.run([*pip, "install", "-r", str(requirements)], check=True)
    if provider.returncode == 0 and subprocess.run(verify_core, capture_output=True).returncode != 0:
        # Repair a broken install of the exact Core without reinstalling its dependencies.
        subprocess.run([*pip, "install", "--force-reinstall", "--no-deps", pin], check=True)
subprocess.run(verify_core, check=True)
print("Pinned Core ready. Restart the PlatformIO terminal or use:")
if os.name == "nt":
    command = "& '" + str(python).replace("'", "''") + "'"
else:
    command = shlex.quote(str(python))
print(f"{command} -m platformio run -d firmware")
