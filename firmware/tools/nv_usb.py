"""Development USB CDC diagnostic client and updater. Never program a connected live bus."""
from __future__ import annotations
import argparse
import pathlib
import time
from image import unpack, BOARD, MAX

def command(port,text,expected=None,timeout=10):
    port.write((text+"\n").encode("ascii"));port.flush()
    until=time.monotonic()+timeout
    while time.monotonic()<until:
        raw=port.readline()
        if not raw:continue
        answer=raw.decode("ascii",errors="replace").strip()
        if answer.startswith("ERR "):raise RuntimeError(answer)
        if expected is None or answer == expected or answer.startswith(expected+" "):return answer
        # Ignore a stale duplicate ACK, never treat it as success.
        if answer.startswith("OK DATA "):continue
        raise RuntimeError(f"Unexpected reply: {answer!r}")
    raise TimeoutError(f"No reply for {text.split()[0]} (do not assume success)")

def connect(port):
    import serial
    return serial.Serial(port,115200,timeout=0.25,write_timeout=5)

def identify(port):
    answer=command(port,"INFO","OK NEKOVIA")
    fields=dict(item.split("=",1) for item in answer.split()[2:] if "=" in item)
    if fields.get("board")!=f"{BOARD:08X}" or int(fields.get("max","0"))!=MAX or fields.get("target_ok")!="1":
        raise RuntimeError("Wrong target / partition")
    return answer,fields

def update(serial_port,image):
    payload,crc=unpack(image)
    with connect(serial_port) as port:
        port.reset_input_buffer()
        print(identify(port)[0])
        command(port,f"BEGIN {len(payload)} {crc:08x}","OK BEGIN",timeout=30)
        for offset in range(0,len(payload),128):
            chunk=payload[offset:offset+128]
            cmd=f"DATA {offset} {chunk.hex()}"
            expected=f"OK DATA {offset+len(chunk)}"
            try:
                reply=command(port,cmd,expected,timeout=6)
            except TimeoutError:
                reply=command(port,cmd,expected,timeout=10)
            if reply!=expected:raise RuntimeError("Incorrect ACK offset")
            if offset%4096==0 or offset+len(chunk)==len(payload):
                print(f"\r{offset+len(chunk)}/{len(payload)}",end="",flush=True)
        print()
        print(command(port,"END","OK READY",timeout=15))
        print(command(port,"REBOOT","OK REBOOT"))
    # Windows may reassign COM during the disconnect, so identify through the
    # same port if it returns; no automatic opening of an arbitrary serial port.
    deadline=time.monotonic()+30
    while time.monotonic()<deadline:
        time.sleep(1)
        try:
            with connect(serial_port) as port:
                answer,fields=identify(port)
                print(answer)
                if fields.get("mode")=="APP" and int(fields.get("active_size","0"))==len(payload) and int(fields.get("active_crc","0"),16)==crc:
                    print("Application responsive and active image CRC/size matches. Perform bench tests.")
                    return
        except (OSError,ValueError,RuntimeError,TimeoutError):pass
    raise RuntimeError("Image was staged; application not confirmed. Reconnect and use INFO; if necessary hold recovery K1 while resetting.")

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--port",required=True,help="e.g. COM15")
    g=p.add_mutually_exclusive_group(required=True)
    g.add_argument("--cmd",help='e.g. "INFO", "STATUS", "TEST CAN1"')
    g.add_argument("--update",type=pathlib.Path)
    p.add_argument("--bench-confirm",action="store_true",help="All industrial/vehicle external buses are disconnected")
    a=p.parse_args()
    if a.update:
        if not a.bench_confirm:p.error("Update requires --bench-confirm")
        update(a.port,a.update.read_bytes())
    else:
        if a.cmd.strip().upper().startswith(("TEST RS232","TEST RS485")) and not a.bench_confirm:
            p.error("Active serial test requires --bench-confirm")
        if a.cmd.strip().split()[0].upper() in {"BEGIN","DATA","END","REBOOT"}:
            p.error("Use --update for firmware")
        with connect(a.port) as port:
            port.reset_input_buffer()
            print(command(port,a.cmd,timeout=30))
if __name__=="__main__":main()
