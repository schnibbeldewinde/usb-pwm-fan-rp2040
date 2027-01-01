#!/usr/bin/python3
"""Firmware upload for RP2040-based devices.

RP2040 has no separate bootloader chip/port like the old ATmega32U4 firmware
used. Instead, rebooting into the bootloader makes the device show up as a
plain USB mass storage drive (normally named "RPI-RP2"); copying a .uf2 file
onto it flashes the new firmware and the device reboots into it automatically.
This module finds that drive and does the copy.
"""

import argparse
import shutil
import sys
import time
from pathlib import Path

DEFAULT_TIMEOUT = 10.0
INFO_FILE_NAME = "INFO_UF2.TXT"


def manual_reboot():
    print("Manually reboot your device into the bootloader now (hold BOOTSEL while "
          "plugging in, or while pressing RESET, depending on your board). Ctrl-C to exit.")


def _candidate_roots():
    if sys.platform.startswith("win"):
        import string
        import ctypes
        bitmask = ctypes.windll.kernel32.GetLogicalDrives()
        for i, letter in enumerate(string.ascii_uppercase):
            if bitmask & (1 << i):
                yield Path("{}:\\".format(letter))
    elif sys.platform == "darwin":
        volumes = Path("/Volumes")
        if volumes.is_dir():
            yield from volumes.iterdir()
    else:
        # Linux auto-mount conventions vary: some mount directly under
        # /media or /run/media (e.g. /media/RPI-RP2), others nest an extra
        # per-user directory (e.g. /media/<user>/RPI-RP2). Check both.
        for base in ("/media", "/run/media"):
            base_path = Path(base)
            if not base_path.is_dir():
                continue
            for entry in base_path.iterdir():
                yield entry
                if entry.is_dir():
                    try:
                        yield from entry.iterdir()
                    except OSError:
                        continue


def find_bootloader_drive():
    for root in _candidate_roots():
        try:
            if (root / INFO_FILE_NAME).is_file():
                return root
        except OSError:
            continue
    return None


def get_bootloader_drive(reboot, timeout):
    print("Waiting for bootloader drive")
    reboot()
    start_time = time.monotonic()
    while True:
        drive = find_bootloader_drive()
        if drive is not None:
            return drive
        if timeout is not None and time.monotonic() > start_time + timeout:
            return None
        time.sleep(0.1)


def upload_firmware(opts, reboot):
    if not hasattr(opts, "bootloader_drive") or opts.bootloader_drive is None:
        try:
            drive = get_bootloader_drive(reboot, opts.timeout)
        except KeyboardInterrupt:
            return 1
        if drive is None:
            sys.exit("Timed out waiting for bootloader drive")
    else:
        drive = Path(opts.bootloader_drive)

    if opts.dry_run:
        print("Would copy {} to {}".format(opts.file, drive))
        return 0

    dest = drive / Path(opts.file).name
    if opts.verbose:
        print("Copying {} to {}".format(opts.file, dest))
    try:
        shutil.copy(opts.file, dest)
    except OSError as ex:
        sys.exit("Error copying firmware file: " + str(ex))
    return 0


# These are shared with other users of the upload_firmware function
def argparse_core_args(parser):
    parser.add_argument("file", help="Path to .uf2 file to upload", metavar="UF2_FILE")
    parser.add_argument("-n",
                        "--dry-run",
                        action="store_true",
                        help="Don't actually write the firmware")
    parser.add_argument("-t",
                        "--timeout",
                        type=int,
                        help="Max time to wait for the bootloader drive to appear, in seconds")
    parser.add_argument("-v", "--verbose", action="store_true", help="Be verbose")


def check_core_args(opts, error):  # pylint: disable=unused-argument
    pass


def parse_args():
    parser = argparse.ArgumentParser(description="RP2040 firmware upload")
    argparse_core_args(parser)
    parser.add_argument("-b",
                        "--bootloader-drive",
                        help="Use specified bootloader drive instead of rebooting device and "
                        "auto-detecting it",
                        metavar="PATH")
    parser.add_argument("-m",
                        "--manual-reboot",
                        action="store_true",
                        help="Prompt user to manually reboot into the bootloader when ready")

    opts = parser.parse_args()
    if (opts.bootloader_drive is not None) + opts.manual_reboot != 1:
        parser.error("Exactly one of --bootloader-drive or --manual-reboot must be specified")
    if not opts.manual_reboot and opts.timeout is None:
        opts.timeout = DEFAULT_TIMEOUT

    return opts


def main():
    opts = parse_args()
    reboot = manual_reboot
    rval = upload_firmware(opts, reboot)
    sys.exit(rval)


if __name__ == "__main__":
    main()
