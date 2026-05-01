#!/usr/bin/env python3
import os
import subprocess
import sys
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[1]
GENERATORS_DIR = REPO_ROOT / "build" / "generators"
CONAN_RUN = GENERATORS_DIR / "conanrun.bat"
VENV_PYTHON = GENERATORS_DIR / "cura_venv" / "Scripts" / "python.exe"
_DLL_DIRECTORY_HANDLES = []


def _running_with_conan_environment() -> bool:
    return bool(os.environ.get("CURA_RESOURCES") and os.environ.get("PYTHONPATH"))


def _restart_with_conan_environment() -> int:
    if not CONAN_RUN.exists():
        raise FileNotFoundError(f"Missing generated Conan runtime environment: {CONAN_RUN}")
    command = f'call "{CONAN_RUN}" && "{VENV_PYTHON}" "{Path(__file__).resolve()}"'
    for arg in sys.argv[1:]:
        command += f' "{arg}"'
    return subprocess.call(command, cwd = str(REPO_ROOT), shell = True)


def _add_path_dll_directories() -> None:
    add_dll_directory = getattr(os, "add_dll_directory", None)
    if add_dll_directory is None:
        return
    python_root = os.environ.get("PYTHON_ROOT", "").split(os.pathsep)[0]
    if python_root:
        cpython_build_bin = Path(python_root).parent / "b" / "src" / "PCbuild" / "amd64"
        if cpython_build_bin.is_dir():
            _DLL_DIRECTORY_HANDLES.append(add_dll_directory(str(cpython_build_bin)))
    pyqt_bin = GENERATORS_DIR / "cura_venv" / "Lib" / "site-packages" / "PyQt6" / "Qt6" / "bin"
    if pyqt_bin.is_dir():
        _DLL_DIRECTORY_HANDLES.append(add_dll_directory(str(pyqt_bin)))
    for path in os.environ.get("PATH", "").split(os.pathsep):
        normalized = os.path.normcase(os.path.normpath(path)) if path else ""
        if not (".conan2" in normalized or os.path.normcase(str(GENERATORS_DIR)) in normalized):
            continue
        if path and os.path.isdir(path):
            _DLL_DIRECTORY_HANDLES.append(add_dll_directory(path))


def main() -> int:
    if os.name == "nt" and not _running_with_conan_environment():
        return _restart_with_conan_environment()

    sys.path = [path for path in sys.path if path]
    sys.path.insert(0, str(REPO_ROOT))
    _add_path_dll_directories()

    import pytest

    return pytest.main(sys.argv[1:])


if __name__ == "__main__":
    raise SystemExit(main())
