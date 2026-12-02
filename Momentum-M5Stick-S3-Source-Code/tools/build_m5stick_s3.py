"""Build and package the StickS3 target; never selects a serial port or flashes."""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
FILES = {
    "bootloader.bin": ("bootloader/bootloader.bin", 0x0),
    "partition-table.bin": ("partition_table/partition-table.bin", 0x8000),
    "momentum_m5sticks3.bin": ("momentum_m5sticks3.bin", 0x10000),
    "storage.bin": ("storage.bin", 0x410000),
}


def package(build: Path, output: Path) -> None:
    config = (build / "sdkconfig").read_text(encoding="utf-8")
    if 'CONFIG_ESPTOOLPY_FLASHSIZE="8MB"' not in config or "partitions_internal_8mb.csv" not in config:
        raise ValueError("Not a StickS3 8 MB configuration")
    app = (build / "momentum_m5sticks3.bin").read_bytes()
    project = app[0x50:0x70].split(b"\0", 1)[0].decode("ascii")
    if len(app) > 0x400000 or app[0] != 0xE9 or project != "momentum_m5sticks3":
        raise ValueError("Wrong project or oversized firmware image")
    if (app[3] >> 4) != 3:
        raise ValueError("Image header must specify 8 MB flash")
    args = json.loads((build / "flasher_args.json").read_text(encoding="utf-8"))
    expected = {offset: name for name, (_, offset) in FILES.items()}
    actual = {int(offset, 0): Path(name).name for offset, name in args["flash_files"].items()}
    if actual != expected:
        raise ValueError(f"Unexpected flash layout: {actual}")
    # Validate every input before touching output files.
    for source, _ in FILES.values():
        if not (build / source).is_file():
            raise FileNotFoundError(build / source)
    if (build / "storage.bin").stat().st_size != 0x3D0000:
        raise ValueError("Wrong onboard storage image size")
    output.mkdir(parents=True, exist_ok=True)
    parts = []
    for name, (source, offset) in FILES.items():
        shutil.copy2(build / source, output / name)
        data = (output / name).read_bytes()
        parts.append({"file": name, "offset": hex(offset), "size": len(data),
                      "sha256": hashlib.sha256(data).hexdigest()})
    version = app[0x30:0x50].split(b"\0", 1)[0].decode("ascii")
    manifest = {"board": "m5stack_sticks3", "chip": "esp32s3", "flash_size": "8MB",
                "project": project, "version": version, "parts": parts,
                "storage": "onboard flash", "ota": False,
                "preserve_files": "Updates write momentum_m5sticks3.bin at 0x10000 only"}
    (output / "build-info.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    rows = "\n".join(f'| `{p["file"]}` | `{p["offset"]}` |' for p in parts)
    (output / "FLASHING.md").write_text(
        "# M5Stick S3 firmware\n\nFor M5Stack StickS3 only. These are not T-Embed images.\n\n"
        f"Version: `{version}`. Flash size: **8 MB**.\n\n"
        "| File | Offset |\n| --- | --- |\n" + rows + "\n\n"
        "Run in this folder from an ESP-IDF terminal; replace COMx with the StickS3 port:\n\n"
        "```text\npython -m esptool --chip esp32s3 --port COMx --after watchdog_reset write_flash --flash_size 8MB "
        "0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 momentum_m5sticks3.bin "
        "0x410000 storage.bin\n```\n\n"
        "The four-part write does not erase NVS. Changing the partition table on a device "
        "with another firmware can still make its previous data inaccessible.\n"
        "storage.bin installs essential resources and replaces files in the onboard volume.\n"
        "For subsequent updates KEEP FILES by writing only the application:\n\n"
        "```text\npython -m esptool --chip esp32s3 --port COMx --after watchdog_reset write_flash "
        "0x10000 momentum_m5sticks3.bin\n```\n\n"
        "There is no SD requirement and no second OTA slot. Add personal files via qFlipper/RPC.\n"
        "This initial port still needs physical hardware validation.\n", encoding="utf-8")
    stale = output / "ota_data_initial.bin"
    if stale.is_file(): stale.unlink()
    print(f"Packaged {version}, {len(app):,} app bytes, in {output}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build_m5stick_s3")
    parser.add_argument("--output", type=Path, default=ROOT / "bin")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--package-only", action="store_true")
    options = parser.parse_args()
    build = options.build_dir.resolve()
    if not options.package_only:
        if options.jobs < 1:
            parser.error("--jobs must be positive")
        idf = Path(os.environ.get("IDF_PATH", "")) / "tools" / "idf.py"
        if not idf.is_file():
            parser.error("Run from an ESP-IDF 5.4.1 terminal with IDF_PATH set")
        subprocess.run([sys.executable, str(idf), "--no-ccache", "-B", str(build),
                        "-D", "FLIPPER_BOARD=m5stack_sticks3", "-D", "IDF_TARGET=esp32s3",
                        "-D", f"SDKCONFIG={build / 'sdkconfig'}", "reconfigure"], cwd=ROOT, check=True)
        subprocess.run(["ninja", "-C", str(build), f"-j{options.jobs}"], cwd=ROOT, check=True)
    package(build, options.output.resolve())


if __name__ == "__main__":
    main()
