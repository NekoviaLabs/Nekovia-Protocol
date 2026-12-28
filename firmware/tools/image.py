"""Nekovia update/factory container. CRC32 = accidental corruption check, NOT a signature."""
from __future__ import annotations
import argparse
import pathlib
import struct
import zlib

BOOT_BASE = 0x08000000
APP_BASE = 0x08010000
APP_END = 0x08040000
HDR = struct.Struct("<8I")
APP_META = APP_END - HDR.size
MAX = APP_META - APP_BASE
MAGIC = 0x5055564E
BOARD = 0x4070E601
FORMAT = 1
ERASED = 0xffffffff

def pad_app(data: bytes) -> bytes:
    data += b"\xff" * (-len(data) % 4)
    validate_vectors(data)
    return data

def validate_vectors(data: bytes) -> None:
    if not 8 <= len(data) <= MAX or len(data) % 4:
        raise ValueError("Invalid app size")
    sp, reset = struct.unpack_from("<II", data)
    if not (0x20000000 < sp <= 0x20020000 and sp % 8 == 0):
        raise ValueError("Invalid initial stack pointer")
    if not (reset & 1 and APP_BASE+8 <= (reset & ~1) < APP_BASE+len(data)):
        raise ValueError("App reset vector not in application region")

def manifest(data: bytes) -> bytes:
    validate_vectors(data)
    return HDR.pack(MAGIC, FORMAT, BOARD, len(data), zlib.crc32(data), APP_BASE, ERASED, ERASED)

def pack(data: bytes) -> bytes:
    data = pad_app(data)
    return manifest(data) + data

def unpack(data: bytes) -> tuple[bytes,int]:
    if len(data) < HDR.size:
        raise ValueError("Truncated header")
    magic, fmt, board, size, crc, target, reserved, applied = HDR.unpack_from(data)
    payload = data[HDR.size:]
    if (magic, fmt, board, target, reserved, applied) != (MAGIC, FORMAT, BOARD, APP_BASE, ERASED, ERASED):
        raise ValueError("Unexpected manifest or board")
    if size != len(payload):
        raise ValueError("Incorrect payload size")
    validate_vectors(payload)
    if zlib.crc32(payload) != crc:
        raise ValueError("CRC32 mismatch")
    return payload,crc

def factory(boot: bytes, app: bytes) -> bytes:
    if not 8 <= len(boot) <= APP_BASE-BOOT_BASE:
        raise ValueError("Boot image size does not match partition")
    sp, reset = struct.unpack_from("<II",boot)
    if not (0x20000000 < sp <= 0x20020000 and sp % 8 == 0 and
            reset & 1 and BOOT_BASE+8 <= (reset&~1) < BOOT_BASE+len(boot)):
        raise ValueError("Invalid boot vectors")
    app = pad_app(app)
    result = bytearray(b"\xff" * (APP_END-BOOT_BASE))
    result[:len(boot)] = boot
    offset = APP_BASE-BOOT_BASE
    result[offset:offset+len(app)] = app
    result[APP_META-BOOT_BASE:] = manifest(app)
    return bytes(result)

def main():
    parser=argparse.ArgumentParser()
    sub=parser.add_subparsers(dest="action",required=True)
    arg=sub.add_parser("pack");arg.add_argument("app",type=pathlib.Path);arg.add_argument("out",type=pathlib.Path)
    arg=sub.add_parser("factory");arg.add_argument("boot",type=pathlib.Path);arg.add_argument("app",type=pathlib.Path);arg.add_argument("out",type=pathlib.Path)
    arg=sub.add_parser("inspect");arg.add_argument("image",type=pathlib.Path)
    args=parser.parse_args()
    if args.action=="pack":args.out.write_bytes(pack(args.app.read_bytes()))
    elif args.action=="factory":args.out.write_bytes(factory(args.boot.read_bytes(),args.app.read_bytes()))
    else:
        body,crc=unpack(args.image.read_bytes());print(f"board={BOARD:08X} target={APP_BASE:08X} size={len(body)} crc={crc:08X}")
if __name__=="__main__":main()
