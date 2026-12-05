"""Build a minimal local test package. This script never publishes anything."""
import argparse
from pathlib import Path
import struct
import zipfile

VERSION = "0.1.0-dev"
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
    readme = (
        "DOOM Rune Trial Investigation " + VERSION + "\n\n"
        "Put dinput8.dll and doom-rune-trial-fix.ini in the DOOM folder,\n"
        "beside DOOMx64.exe and DOOMx64vk.exe. Use OpenGL for this test build.\n\n"
        "Diagnostic prototype. No repair was needed in the observed case.\n"
        "The optional RuneRewards experiment is disabled by default.\n\n"
        "Press top-row 0 for the console. Enter runeFixStatus to check\n"
        "rune ownership. Press Escape to close the console.\n\n"
        "Back up your saves before testing any reward experiment.\n"
    )
    license_text = (ROOT / "LICENSE").read_text() + "\n\nMinHook license\n\n"
    license_text += (ROOT / "third_party/minhook/LICENSE.txt").read_text()
    files = {
        "dinput8.dll": data,
        "doom-rune-trial-fix.ini": (ROOT / "doom-rune-trial-fix.ini").read_bytes(),
        "README.txt": readme.encode(),
        "LICENSE.txt": license_text.encode(),
    }
    args.output.mkdir(parents=True, exist_ok=True)
    output = args.output / f"doom-rune-trial-fix-{VERSION}.zip"
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for name, contents in files.items():
            archive.writestr(name, contents)
    print(output.resolve())


if __name__ == "__main__":
    main()
