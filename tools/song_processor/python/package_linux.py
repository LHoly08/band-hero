"""Build the relocatable Linux distribution from the splitter virtual environment."""

import re
import shutil
import subprocess
import sys
import sysconfig
import tempfile
from pathlib import Path

from huggingface_hub import constants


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


def copy_python(runtime: Path):
    if sys.prefix == sys.base_prefix:
        raise SystemExit("Set SONG_PROCESSOR_PYTHON in CMake to the splitter virtual environment.")
    (runtime / "bin").mkdir()
    shutil.copy2(Path(sys.executable).resolve(), runtime / "bin/python3")
    stdlib = Path(sysconfig.get_path("stdlib"))
    shutil.copytree(
        stdlib, runtime / "lib" / stdlib.name,
        ignore=shutil.ignore_patterns("__pycache__", "site-packages", "dist-packages",
                                     "sitecustomize.py", "config-*", "*.pyc"),
    )
    shutil.copytree(
        sysconfig.get_path("purelib"), runtime / "packages",
        ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "*.pth", "__editable__*",
                                     "band_hero_stem_splitter-*", "stem_splitter",
                                     "direct_url.json", "pip", "pip-*.dist-info"),
    )


def copy_binaries(cmake: str, folder: Path, binaries: list[str]):
    libs = folder / "lib"
    libs.mkdir()
    for binary in binaries:
        shutil.copy2(binary, folder)
        # Keep the host's glibc, Vulkan loader and hardware drivers.
        output = subprocess.check_output(["ldd", binary], text=True)
        for line in output.splitlines():
            parts = line.split()
            if len(parts) < 3 or parts[1] != "=>":
                continue
            if parts[0] in ("libstdc++.so.6", "libgcc_s.so.1") or parts[0].startswith("libcudart.so"):
                shutil.copy2(parts[2], libs / parts[0])
    script = Path(__file__).resolve().parents[1] / "cmake/PortableRPath.cmake"
    subprocess.run([cmake, f"-DBUNDLE={folder}", "-P", script], check=True)


def main():
    cmake, output, *binaries = sys.argv[1:]
    destination = Path(output)
    marker = ".song-processor-bundle"
    if destination.exists() and not (destination / marker).is_file():
        raise SystemExit(f"Refusing to replace unrecognized folder {destination}")

    with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
        stage = Path(temp) / "new"
        stage.mkdir()
        runtime = stage / "runtime"
        copy_binaries(cmake, stage, binaries)
        copy_model(runtime)
        copy_python(runtime)
        (stage / marker).touch()
        if destination.exists():
            destination.rename(Path(temp) / "previous")
        stage.rename(destination)
    print(f"Copy the entire directory: {destination}")


if __name__ == "__main__":
    main()
