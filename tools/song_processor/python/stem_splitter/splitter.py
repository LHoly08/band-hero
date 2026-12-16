from __future__ import annotations

import os
import sys
from pathlib import Path
from shutil import copy2

# The portable launcher disables site initialization and supplies its own packages.
if __name__ == "__main__" and len(sys.argv) == 4:
    runtime = Path(sys.argv[3])
    sys.path.insert(0, str(runtime / "packages"))
    os.environ["HF_HUB_CACHE"] = str(runtime / "models")
    os.environ["HF_HUB_OFFLINE"] = "1"

import torch
from demucs.api import Separator, save_audio

class Splitter:
    def __init__(self: Splitter, filename: str, extension: str, path):
        self.__filename = filename
        self.__extension = extension
        self.__path = path

    def split(self, output_dir: Path | None = None):
        song: Path = Path(self.getPath())

        if not song.is_file():
            raise FileNotFoundError(song)

        if output_dir is None:
            output_dir = Path("Songs") / self.__filename / "Audio"
        output_dir.mkdir(parents=True, exist_ok=True)

        separator: Separator = Separator(
            model="htdemucs_6s",
            device="cuda" if torch.cuda.is_available() else "cpu",
        )

        original, stems = separator.separate_audio_file(str(song))

        main_path = output_dir / "main.mp3"
        if song.suffix.lower() == ".mp3":
            if song.resolve() != main_path.resolve():
                copy2(song, main_path)
        else:
            save_audio(original, str(main_path), samplerate=separator.samplerate)
        print(main_path)

        for name, audio in stems.items():
            path = output_dir / f"{name}.wav"
            save_audio(audio, str(path), samplerate=separator.samplerate)
            print(path)

    def getPath(self: Splitter) -> str:
        return str(Path(self.__path) / (self.__filename + self.__extension))

    __filename: str
    __extension: str
    __path: str


# The native processor embeds this module and passes paths as separate arguments.
if __name__ == "__main__":
    source = Path(sys.argv[1])
    Splitter(source.stem, source.suffix, source.parent).split(Path(sys.argv[2]))
