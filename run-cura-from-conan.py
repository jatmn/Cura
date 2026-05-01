import os
import runpy
import subprocess
import sys
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parent
GENERATORS_DIR = REPO_ROOT / "build" / "generators"
CONAN_RUN = GENERATORS_DIR / "conanrun.bat"
VENV_PYTHON = GENERATORS_DIR / "cura_venv" / "Scripts" / "python.exe"
_DLL_DIRECTORY_HANDLES = []


def _running_with_conan_environment() -> bool:
    return bool(os.environ.get("CURA_RESOURCES") and os.environ.get("PYTHONPATH"))


def _restart_with_conan_environment() -> int:
    if not CONAN_RUN.exists():
        raise FileNotFoundError(f"Missing generated Conan runtime environment: {CONAN_RUN}")
    python = VENV_PYTHON if VENV_PYTHON.exists() else Path(sys.executable)
    command = " && ".join([
        f"call {subprocess.list2cmdline([str(CONAN_RUN)])}",
        subprocess.list2cmdline([str(python), str(Path(__file__).resolve()), *sys.argv[1:]])
    ])
    return subprocess.call(["cmd.exe", "/d", "/c", command], cwd = str(REPO_ROOT))


def _add_path_dll_directories() -> None:
    add_dll_directory = getattr(os, "add_dll_directory", None)
    if add_dll_directory is None:
        return
    allowed_roots = [
        str(GENERATORS_DIR.resolve()).lower(),
        str((Path.home() / ".conan2").resolve()).lower()
    ]

    def add_directory(path: Path) -> None:
        if path.is_dir():
            _DLL_DIRECTORY_HANDLES.append(add_dll_directory(str(path)))

    python_root = os.environ.get("PYTHON_ROOT", "").split(os.pathsep)[0]
    if python_root:
        cpython_build_bin = Path(python_root).parent / "b" / "src" / "PCbuild" / "amd64"
        add_directory(cpython_build_bin)
    pyqt_bin = GENERATORS_DIR / "cura_venv" / "Lib" / "site-packages" / "PyQt6" / "Qt6" / "bin"
    add_directory(pyqt_bin)
    for path in os.environ.get("PATH", "").split(os.pathsep):
        if not path:
            continue
        resolved = str(Path(path).resolve()).lower()
        if any(resolved.startswith(root) for root in allowed_roots):
            add_directory(Path(path))


def main() -> int:
    if os.name == "nt" and not _running_with_conan_environment():
        return _restart_with_conan_environment()

    sys.path = [path for path in sys.path if path]
    sys.path.insert(0, str(REPO_ROOT))
    _add_path_dll_directories()

    app = REPO_ROOT / "cura_app.py"
    sys.argv = [str(app), *sys.argv[1:]]
    runpy.run_path(str(app), run_name = "__main__")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
