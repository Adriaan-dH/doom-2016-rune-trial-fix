"""Build the minimal release ZIP. This script never publishes anything."""
import argparse
from pathlib import Path
import struct
import zipfile

VERSION = "0.2.0"
ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build-win")
    parser.add_argument("--output", type=Path, default=ROOT / "dist")
    args = parser.parse_args()
    dll = args.build / "dinput8.dll"
    data = dll.read_bytes()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[:2] != b"MZ" or data[pe:pe + 4] != b"PE\0\0":
        parser.error("The build output is not a Windows binary")
    if struct.unpack_from("<H", data, pe + 4)[0] != 0x8664:
        parser.error("The DLL must be built for x64")
    # Include required notices in the README to keep the ZIP to two files.
    readme = (
        "DOOM Rune Trial Fix " + VERSION + "\n\n"
        "Close DOOM. Place dinput8.dll in the DOOM installation folder beside\n"
        "DOOMx64.exe and DOOMx64vk.exe. Launch with OpenGL and load the campaign\n"
        "slot that owns all twelve runes. Use Mission Select if it is complete.\n"
        "The achievement check is automatic. No settings file is needed.\n\n"
        "License notices\n\n"
    )
    readme += (ROOT / "LICENSE").read_text() + "\n\n"
    readme += (ROOT / "third_party/minhook/LICENSE.txt").read_text(encoding="utf-8-sig")
    files = {"dinput8.dll": data, "README.txt": readme.encode("utf-8")}
    args.output.mkdir(parents=True, exist_ok=True)
    output = args.output / f"doom-rune-trial-fix-{VERSION}.zip"
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name, contents in files.items():
            archive.writestr(name, contents)
    print(output.resolve())


if __name__ == "__main__":
    main()
