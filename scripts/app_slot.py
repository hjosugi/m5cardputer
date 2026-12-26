#!/usr/bin/env python3
"""Cardputer のアプリ枠を 1 つだけ書き換え、ほかのアプリと設定を残す。

M5Launcher が作った区画をそのまま使う。0x0 から書く通常の方法と違い、
Launcher、ほかのアプリ、NVS には触れない。
"""

from __future__ import annotations

import argparse
import binascii
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TABLE_OFFSET, TABLE_SIZE = 0x8000, 0xC00
SECTOR = 0x1000
CHIP = "esp32s3"
FLASH_SIZE = 8 * 1024 * 1024


class SlotError(RuntimeError):
    pass


@dataclass(frozen=True)
class Partition:
    name: str
    type: int
    subtype: int
    offset: int
    size: int

    @property
    def ota_index(self) -> int | None:
        if self.type == 0 and 0x10 <= self.subtype < 0x20:
            return self.subtype - 0x10
        return None


def parse_table(table: bytes) -> list[Partition]:
    partitions = []
    for start in range(0, len(table) - 31, 32):
        entry = table[start : start + 32]
        if entry[:2] != b"\xaa\x50":
            break
        kind, subtype, offset, size = struct.unpack("<BBII", entry[2:12])
        name = entry[12:28].split(b"\0")[0].decode("ascii", "replace")
        partitions.append(Partition(name, kind, subtype, offset, size))
    if not partitions:
        raise SlotError("パーティション表を読めません。")
    return partitions


def sequence_crc(sequence: int) -> int:
    return binascii.crc32(struct.pack("<I", sequence), 0xFFFFFFFF) & 0xFFFFFFFF


def active_sequence(sector: bytes) -> int:
    sequence, state, crc = (*struct.unpack("<I", sector[:4]), *struct.unpack("<II", sector[24:32]))
    # 3 = invalid, 4 = aborted。ブートローダーと同じく無効な記録は無視する。
    if sequence in (0, 0xFFFFFFFF) or crc != sequence_crc(sequence) or state in (3, 4):
        return 0
    return sequence


def select_slot(otadata: bytes, index: int, count: int) -> bytes:
    """otadata を、ota_<index> から起動する内容にする。古い側だけを書き換える。"""
    if len(otadata) != 2 * SECTOR or not 0 <= index < count:
        raise SlotError("otadata の大きさか枠の番号が不正です。")
    sequences = [active_sequence(otadata[:SECTOR]), active_sequence(otadata[SECTOR:])]
    newest = max(sequences)
    sequence = newest + 1
    while (sequence - 1) % count != index:
        sequence += 1
    record = struct.pack("<I", sequence) + b"\xff" * 24 + struct.pack("<I", sequence_crc(sequence))
    target = 0 if sequences[0] <= sequences[1] else 1
    result = bytearray(otadata)
    result[target * SECTOR : (target + 1) * SECTOR] = record.ljust(SECTOR, b"\xff")
    return bytes(result)


def read_env(path: Path) -> dict[str, str]:
    values = {}
    for text in path.read_text(encoding="utf-8").splitlines():
        if text and not text.startswith("#") and "=" in text:
            key, value = text.split("=", 1)
            values[key] = value
    return values


def bound_port(env: dict[str, str]) -> str:
    port = os.path.realpath(env["M5_PORT"])
    name = Path(port).name
    device = Path("/sys/class/tty", name, "device").resolve().parent
    try:
        serial = (device / "serial").read_text().strip()
    except OSError as error:
        raise SlotError("設定した Cardputer が接続されていません。") from error
    if not env.get("M5_USB_SERIAL") or serial != env["M5_USB_SERIAL"]:
        raise SlotError("接続中の機器が .env の Cardputer と一致しません。")
    return port


def find_esptool() -> str:
    path = shutil.which("esptool")
    if path is None:
        raise SlotError("esptool がありません。nix develop の中で実行してください。")
    return path


def esptool(port: str, *arguments: str, after: str = "no-reset") -> None:
    command = [find_esptool(), "--chip", CHIP, "--port", port, "--baud", "921600", "--after", after, *arguments]
    result = subprocess.run(command, capture_output=True, text=True, timeout=300)
    if result.returncode:
        # 出力には MAC アドレスが含まれるので、その行を除く。
        output = (result.stdout + result.stderr).splitlines()
        raise SlotError("\n".join(text for text in output if "MAC" not in text)[-1500:])


def read_flash(port: str, offset: int, size: int, directory: Path) -> bytes:
    target = directory / f"{offset:x}.bin"
    esptool(port, "read-flash", hex(offset), hex(size), str(target))
    return target.read_bytes()


def latest_backup() -> Path:
    backups = sorted((ROOT / ".local/backups/cardputer-adv").glob("*/flash*.bin"))
    if not backups:
        raise SlotError("全 Flash のバックアップがありません。task device:backup:run を先に実行してください。")
    backup = backups[-1]
    if backup.stat().st_size != FLASH_SIZE:
        raise SlotError("バックアップの大きさが 8 MB ではありません。")
    expected = Path(f"{backup}.sha256").read_text().split()[0]
    if hashlib.sha256(backup.read_bytes()).hexdigest() != expected:
        raise SlotError("バックアップの SHA-256 が一致しません。")
    return backup


def describe(partitions: list[Partition]) -> None:
    for item in partitions:
        note = f"ota_{item.ota_index}" if item.ota_index is not None else ""
        print(f"{item.name:10} offset={item.offset:#08x} size={item.size:#08x} {note}")


def install(arguments: argparse.Namespace) -> None:
    app = arguments.app.read_bytes()
    if app[:1] != b"\xe9":
        raise SlotError("ESP32 のアプリイメージではありません。")
    port = bound_port(read_env(arguments.env))
    backup = latest_backup().read_bytes()
    with tempfile.TemporaryDirectory() as name:
        directory = Path(name)
        table = read_flash(port, TABLE_OFFSET, TABLE_SIZE, directory)
        if table != backup[TABLE_OFFSET : TABLE_OFFSET + TABLE_SIZE]:
            raise SlotError("区画がバックアップ時から変わっています。バックアップを取り直してください。")
        partitions = parse_table(table)
        slots = [item for item in partitions if item.ota_index is not None]
        chosen = next((item for item in slots if item.name == arguments.slot), None)
        if chosen is None:
            raise SlotError(f"枠 {arguments.slot} がありません: {', '.join(item.name for item in slots)}")
        if len(app) > chosen.size:
            raise SlotError(f"アプリが枠より大きいです: {len(app)} > {chosen.size}")
        otadata = next(item for item in partitions if item.type == 1 and item.subtype == 0)
        current = read_flash(port, otadata.offset, otadata.size, directory)
        selected = directory / "otadata.bin"
        selected.write_bytes(select_slot(current, chosen.ota_index, len(slots)))
        print(f"{chosen.name} ({chosen.offset:#x}) に {len(app)} bytes を書き込みます。")
        esptool(port, "write-flash", hex(chosen.offset), str(arguments.app))
        esptool(port, "write-flash", hex(otadata.offset), str(selected))
        esptool(port, "verify-flash", hex(chosen.offset), str(arguments.app), hex(otadata.offset), str(selected),
                after="hard-reset")
    print("書き込みと照合が完了しました。次の起動はこの枠からです。")


def restore(arguments: argparse.Namespace) -> None:
    port = bound_port(read_env(arguments.env))
    backup = arguments.backup.read_bytes() if arguments.backup else latest_backup().read_bytes()
    partitions = parse_table(backup[TABLE_OFFSET : TABLE_OFFSET + TABLE_SIZE])
    chosen = next((item for item in partitions if item.name == arguments.slot), None)
    otadata = next(item for item in partitions if item.type == 1 and item.subtype == 0)
    if chosen is None:
        raise SlotError(f"枠 {arguments.slot} がバックアップにありません。")
    with tempfile.TemporaryDirectory() as name:
        directory = Path(name)
        table = read_flash(port, TABLE_OFFSET, TABLE_SIZE, directory)
        if table != backup[TABLE_OFFSET : TABLE_OFFSET + TABLE_SIZE]:
            raise SlotError("区画がバックアップ時から変わっています。")
        pieces = []
        for item in (chosen, otadata):
            path = directory / f"{item.name}.restore"
            path.write_bytes(backup[item.offset : item.offset + item.size])
            pieces += [hex(item.offset), str(path)]
        esptool(port, "write-flash", *pieces)
        esptool(port, "verify-flash", *pieces, after="hard-reset")
    print(f"{chosen.name} と起動先をバックアップの内容に戻しました。")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--env", type=Path, default=ROOT / ".env")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list", help="最新のバックアップにある区画を表示する（実機に触れない）")
    for name, help_text in (("install", "アプリを枠へ書き込む"), ("restore", "枠をバックアップから戻す")):
        command = commands.add_parser(name, help=help_text)
        command.add_argument("--slot", required=True)
        command.add_argument("--allow-flash", action="store_true")
        if name == "install":
            command.add_argument("app", type=Path)
        else:
            command.add_argument("--backup", type=Path)
    arguments = parser.parse_args()
    try:
        if arguments.command == "list":
            backup = latest_backup().read_bytes()
            describe(parse_table(backup[TABLE_OFFSET : TABLE_OFFSET + TABLE_SIZE]))
        elif not arguments.allow_flash:
            raise SlotError("Flash を書き換えます。対象を確認して --allow-flash を付けてください。")
        else:
            {"install": install, "restore": restore}[arguments.command](arguments)
    except (SlotError, OSError, subprocess.TimeoutExpired) as error:
        print(f"エラー: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
