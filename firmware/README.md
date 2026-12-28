# Nekovia Protocol — diagnostic firmware 0.0.1-dev.1

**Development / private laboratory only.** This is a new pre-release, not hardware-validated. Do not connect any live industrial/automotive bus during first flash or active tests. The exact board revision, original firmware, flash capacity, power jumper and clock must be checked before programming. Published JZ-F407VET6 schematic and pinout are the provisional source. No protected readout is bypassed.

## Architecture

JZ-F407VET6, STM32F407VE 512 KiB flash, 25 MHz HSE / PLL 168 MHz / 48 MHz USB. USB FS mini-USB PA11/PA12, board USB-A host PB14/PB15 not used. RS232 PA9/PA10 means USB VBUS sensing is disabled; check J5 against the actual board before using USB power. Do not feed USB and external 5 V simultaneously without verifying the power circuit. LEDs PE13/14/15 and keys PE10/11/12 active low; RS485 PD7 DE held low. CAN TX outputs are recessive GPIO HIGH. No automatic external RS232, RS485, CAN, or Ethernet TX. All hardware tests remain **NOT_TESTED** until run on this actual board.

| Region | Address | Size |
|---|---|---:|
| Bootloader, sectors 0–3 | 0x08000000–0x0800FFFF | 64 KiB |
| Application, sectors 4–5 | 0x08010000–0x0803FFFF | 192 KiB (last 32 bytes manifest) |
| Staging, sectors 6–7 | 0x08040000–0x0807FFFF | 256 KiB (first 32 bytes manifest) |

First flash: use a verified ST-Link and a full factory image via SWD. Back up the entire existing flash, read option bytes and chip ID first; IF read protected, stop instead of removing protection. Verify STM32F405/407 family ID 0x413 and 512 KiB flash, disconnect all test equipment. Factory image intentionally occupies sectors 0–5, erases/replaces original code there; avoid mass erase unless explicitly needed. Factory image must be flashed at **0x08000000** with byte verification. The .nvfw image is NOT a raw factory image. Bootloader does NOT support self-update.

To enter recovery, hold button wired to PE10 (S1 in schematic) during reset; release and reset to apply pending update / start valid app. Recovery is also entered if no valid active application or an installation fails. The application and recovery both provide USB CDC update commands. On USB port change select the new COM explicitly. If USB still fails, SWD recovery remains available; no reliance on network.

## Build

First install GNU Arm Embedded GCC (e.g. Ubuntu 24.04 packages gcc-arm-none-eabi and libnewlib-arm-none-eabi, make, git, Python 3).
Use **libopencm3** pinned to a3977e14519e4cff8d1feb96445655465797908b:

```sh
# from repository root
mkdir -p .deps
git clone https://github.com/libopencm3/libopencm3.git .deps/libopencm3
git -C .deps/libopencm3 checkout --detach a3977e14519e4cff8d1feb96445655465797908b
make -C .deps/libopencm3 TARGETS=stm32/f4 -j2
make -C firmware test test-storage
make -C firmware all
```

Artifacts in firmware/build:
- factory-0.0.1-dev.1.bin: initial combined bootloader + application + application manifest; flash once at 0x08000000 using SWD;
- update-0.0.1-dev.1.nvfw: USB updater input (development CRC32 container);
- boot.elf, app.elf, .hex, .bin, .map and object files for debugging/relinking. Do not flash app.hex alone on a blank chip; it lacks the active metadata.
- USB VID/PID 1209:0001 is [private test only](https://pid.codes/1209/0001/), not unique and MUST NOT be used for redistribution, sale or manufacturing. Allocate a proper VID/PID before product distribution.

Dependency: libopencm3 is LGPL-3.0-or-later; its pinned complete source and license notices must be retained for any compliant distribution, and the linked objects/rebuild recipe allow relinking. No code from HydraFW or proprietary reference GUIs copied. Project licensing decision still open; this is lab-development code. Do not publish production firmware until licensing/USB ID and authentication review.

## USB commands (terminal, 115200 baud setting, newline)

The diagnostic COM port is a virtual USB CDC ACM, baud setting does not affect USB transport. A one-line request/one-line response, ASCII, stop-and-wait. Send LF or CRLF. Responses `OK ...` or `ERR ...`. No unattended active tests.

| Command | Result |
|---|---|
| INFO | mode BOOT/APP, firmware version, board ID, target suitability, active image length & CRC |
| STATUS | buttons mask, SD detect, active/stage metadata, capability limits |
| LED 1 1 / LED 1 0 | LED1 on/off; 1–3 |
| TEST CAN1 / TEST CAN2 | silent internal loopback, physical CAN TX disconnected from bxCAN |
| TEST RS232 BENCH | explicit external loopback: DB9 RX/TX jumpered only, 115200 8N1 |
| TEST RS485 BENCH | external responder must echo 55 AA 4E 56 after DE drops; no simultaneous TX |
| TEST ETH | MDIO PHY ID + link status, not TCP/IP |
| TEST SD | socket detect only; read/write NOT_TESTED |
| REBOOT | ACK then reset |
| BEGIN length crc32hex | erase STAGE only, validate target and image length |
| DATA offset hexbytes | up to 128 bytes, 4-aligned, strictly sequential; duplicate identical chunk acknowledged |
| END | verify vectors, length, CRC, then commit manifest |
| ABORT | discard partial session (does not cancel committed update) |

Commands can be used via Python/pyserial on Windows:
```powershell
py -m pip install pyserial
py firmware/tools/nv_usb.py --port COM15 --cmd INFO
py firmware/tools/nv_usb.py --port COM15 --cmd "TEST CAN1"
py firmware/tools/nv_usb.py --port COM15 --update firmware/build/update-0.0.1-dev.1.nvfw --bench-confirm
```

No active update performed merely by reading INFO. The updater validates local manifest, board ID, size and CRC, then checks active CRC and length after reboot. If COM reassigns or communication stops, outcome is unconfirmed; reconnect and query INFO rather than assuming success.

## Update safety / Wi-Fi plan

A valid application is never erased until a complete staged image passes bounds, vector and CRC checks. Manifest magic is written last. Bootloader copies only into sectors 4–5; stage untouched until next valid BEGIN; sectors 0–3 cannot be erased by protocol. After interrupted install the verified stage is retried at reset. Corrupted images fail validation. This is staged copy/retry, **not an A/B rollback to a previous healthy application**; a logically broken but CRC-valid new image requires recovery. Brownouts during real flash operations require physical bench testing. The board supply must be stable 3.3 V (x32 programming). No secure boot, anti-rollback, cryptographic signature, or encrypted transport implemented at this stage: CRC detects mistakes only, not a malicious image. Keep USB physically controlled.

A transport-independent `nv_command` parser is already shared; future ESP32 firmware will provide framed SPI messages, explicit authentication, signed image validation, single update owner, and recovery tested under disconnection. **Wi-Fi update is not operational** until that hardware and security layer are implemented. The future Windows app can integrate USB command transport now; do not enable updating over an untrusted network as-is.

## Test status

Native software tests cover image header, size, vectors, CRC, app range, factory composition, simulated flash cuts during installation and boot partition protection. Simulation is not actual STM32 flash testing. USB enumeration, LEDs, keys, RS232/485, CAN external bus, PHY, microSD and exact board revision all remain NOT_TESTED. SD file read/write, Ethernet IP and TTL expansion intentionally not included in this initial diagnostic pre-release.
