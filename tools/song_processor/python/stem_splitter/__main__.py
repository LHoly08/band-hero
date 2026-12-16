import argparse
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--name", required=True, dest="songname")
    parser.add_argument("--ftype", default="mp3", dest="extension")
    parser.add_argument("--path", default="", type=Path)
    args = parser.parse_args()

    if __package__:
        from .splitter import Splitter
    else:
        from splitter import Splitter

    splitter = Splitter(args.songname, "." + args.extension, args.path)
    try:
        splitter.split()
    except Exception as error:
        parser.exit(1, f"Could not split {splitter.getPath()}: {error}\n")


if __name__ == "__main__":
    main()
