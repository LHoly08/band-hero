"""Build the relocatable distribution from the splitter virtual environment."""

import os
import re
import shutil
import subprocess
import sys
import sysconfig
import tempfile
from importlib import metadata
from pathlib import Path

from huggingface_hub import constants
from packaging.requirements import Requirement
from packaging.utils import canonicalize_name

if sys.platform == "darwin":
    from delocate import delocate_path

ROOT = Path(__file__).resolve().parents[1]


def copy_model(runtime: Path):
    # Copy just the active checkpoint, dereferencing Hugging Face's blob links.
    # Never include the rest of the user's cache or their Hugging Face token.
    name = "models--adefossez--HTDemucs-6s"
    cache = Path(constants.HF_HUB_CACHE) / name
    ref = cache / "refs/main"
    if not ref.is_file():
        raise SystemExit("Run song_processor process once to cache htdemucs_6s before packaging.")
    revision = ref.read_text().strip()
    if not re.fullmatch(r"[a-f0-9]{40}", revision):
        raise SystemExit("Invalid htdemucs_6s cache revision")
    model = runtime / "models" / name
    (model / "refs").mkdir(parents=True)
    shutil.copy2(ref, model / "refs/main")
    snapshot = Path("snapshots") / revision
    (model / snapshot).mkdir(parents=True)
    for filename in ("htdemucs_6s.yaml", "5c90dfd2.safetensors"):
        shutil.copy2(cache / snapshot / filename, model / snapshot / filename)


def copy_packages(destination: Path):
    # Some virtual environments inherit packages from the base installation.
    pending = ["demucs", "numpy", "torch", "packaging"]
    copied = set()
    while pending:
        name = canonicalize_name(pending.pop())
        if name in copied:
            continue
        dist = metadata.distribution(name)
        copied.add(name)
        for requirement in map(Requirement, dist.requires or []):
            if not requirement.marker or requirement.marker.evaluate({"extra": ""}):
                pending.append(requirement.name)
        if not dist.files:
            raise SystemExit(f"Install {name} from a wheel before packaging")
        for file in dist.files:
            if name == "torch" and file.parts[:2] == ("torch", "include"):
                continue  # C++ development headers can exceed Windows path limits.
            if (file.is_absolute() or ".." in file.parts or "__pycache__" in file.parts
                    or file.suffix in {".pyc", ".pdb", ".pth", ".lib"} or file.name == "direct_url.json"):
                continue
            source = dist.locate_file(file)
            if source.is_file():
                target = destination / file
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, target)


def copy_windows_python(runtime: Path):
    base = Path(sys.base_prefix)
    version = f"python{sys.version_info.major}{sys.version_info.minor}"
    for name in ("python.exe", "python3.dll", version + ".dll", "LICENSE.txt"):
        shutil.copy2(base / name, runtime)
    shutil.copytree(base / "DLLs", runtime / "DLLs", ignore=shutil.ignore_patterns("*.pdb"))
    (runtime / (version + "._pth")).write_text(".\nLib\nDLLs\npackages\n")
    for dll in base.glob("vcruntime*.dll"):
        shutil.copy2(dll, runtime)

    # PyTorch also needs the Visual C++ redistributable on a clean PC.
    redist = os.getenv("VCToolsRedistDir")
    if redist:
        roots = [Path(redist)]
    else:
        vs = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio"
        roots = sorted(vs.glob("*/*/VC/Redist/MSVC/*"), reverse=True)
    for root in roots:
        for crt in root.glob("x64/Microsoft.VC*.CRT"):
            for dll in crt.glob("*.dll"):
                shutil.copy2(dll, runtime)
            return
    print("No VC++ redist found. Install the Visual C++ runtime on the destination.")


def copy_python(runtime: Path):
    stdlib = Path(sysconfig.get_path("stdlib"))
    if sys.platform == "win32":
        copy_windows_python(runtime)
        target = runtime / "Lib"
    else:
        (runtime / "bin").mkdir()
        shutil.copy2(Path(sys.executable).resolve(), runtime / "bin/python3")
        target = runtime / "lib" / stdlib.name
    shutil.copytree(
        stdlib, target,
        ignore=shutil.ignore_patterns("__pycache__", "site-packages", "dist-packages",
                                     "sitecustomize.py", "config-*", "*.pyc"),
    )
    copy_packages(runtime / "packages")


def copy_linux(cmake: str, folder: Path, binaries: list[str]):
    libs = folder / "lib"
    libs.mkdir()
    for binary in binaries:
        # Keep the host's glibc, Vulkan loader and hardware drivers.
        output = subprocess.check_output(["ldd", binary], text=True)
        for line in output.splitlines():
            parts = line.split()
            if len(parts) < 3 or parts[1] != "=>":
                continue
            if parts[0] in ("libstdc++.so.6", "libgcc_s.so.1") or parts[0].startswith("libcudart.so"):
                shutil.copy2(parts[2], libs / parts[0])
    script = ROOT / "cmake/PortableRPath.cmake"
    subprocess.run([cmake, f"-DBUNDLE={folder}", "-P", script], check=True)


def relocate_macos(stage: Path):
    # Standalone Python builds can load libpython relative to the interpreter.
    # Framework builds instead reference the original framework by absolute path.
    for lib in (Path(sys.base_prefix) / "lib").glob("libpython*.dylib"):
        shutil.copy2(lib, stage / "runtime/lib")
    delocate_path(str(stage), str(stage / "lib"),
                  executable_path=str(Path(sys.executable).resolve().parent),
                  sanitize_rpaths=True)


def check_bundle(stage: Path, executable: str):
    runtime = stage / "runtime"
    python = runtime / ("python.exe" if sys.platform == "win32" else "bin/python3")
    env = dict(os.environ, HF_HUB_CACHE=str(runtime / "models"), HF_HUB_OFFLINE="1")
    if sys.platform == "win32":
        env["PATH"] = str(Path(os.environ["SystemRoot"]) / "System32")
    subprocess.run([stage / executable, "check", "--backend", "cpu"], env=env, check=True)
    subprocess.run([python, "-I", "-B", "-S", "-c",
                    "import os, sys; "
                    "assert os.path.samefile(sys.base_prefix, sys.argv[1]), sys.base_prefix; "
                    "sys.path.insert(0, os.path.join(sys.argv[1], 'packages')); "
                    "from demucs.api import Separator, save_audio; "
                    "Separator(model='htdemucs_6s', device='cpu')",
                    runtime], env=env, check=True)


def main():
    cmake, output, compiler, cuda, *binaries = sys.argv[1:]
    if sys.prefix == sys.base_prefix:
        raise SystemExit("Set SONG_PROCESSOR_PYTHON in CMake to the splitter virtual environment.")
    destination = Path(output)
    marker = ".song-processor-bundle"
    if destination.exists() and not (destination / marker).is_file():
        raise SystemExit(f"Refusing to replace unrecognized folder {destination}")

    with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
        stage = Path(temp) / "new"
        stage.mkdir()
        runtime = stage / "runtime"
        for binary in binaries:
            shutil.copy2(binary, stage)
        if sys.platform == "win32":
            subprocess.run([cmake, f"-DBUNDLE={stage.as_posix()}", f"-DCOMPILER={compiler}",
                            f"-DCUDA={cuda}", "-P", ROOT / "cmake/PortableWindows.cmake"], check=True)
        elif sys.platform == "linux":
            copy_linux(cmake, stage, binaries)
        copy_model(runtime)
        copy_python(runtime)
        if sys.platform == "darwin":
            relocate_macos(stage)
        check_bundle(stage, Path(binaries[0]).name)
        (stage / marker).touch()
        if destination.exists():
            destination.rename(Path(temp) / "previous")
        stage.rename(destination)
    print(f"Copy the entire directory: {destination}")


if __name__ == "__main__":
    main()
