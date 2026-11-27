#!/usr/bin/env python3
"""las_vesc_conf.py — läser VESC:arnas inställningar (mcconf) och firmwareversion
via styrkortet, UTAN att ändra något. Används för att jämföra VESC:arna, t.ex.
batterigränserna (l_battery_cut_start/end) när bara vissa hjul bromsar vid låg
batterinivå.

Körs på robotens Pi via Car_Clients TCP-port 8300 (samma väg som
satt_heartbeat.py). Ingen annan klient får vara ansluten (RControlStation,
Robotstyrning/robotd), annars avvisas eller tar verktyget över anslutningen.

  python3 las_vesc_conf.py 125 94 113          läs och spara rådata i ./vesc_conf_ID.bin
  python3 las_vesc_conf.py --bil 6 125 94 113

Vägen: [bil][CMD_VESC_FWD][COMM_FORWARD_CAN][mål-ID][COMM_GET_MCCONF]. Styrkortet
skickar paketet till den VESC det senast pratade med, som vidarebefordrar det på
CAN till mål-ID:t, och svaret går samma väg tillbaka. Är mellan-VESC:en själv
målet får man inget svar; då görs ett nytt försök (styrkortet byter VESC hela tiden).
Endast läskommandon skickas (FW_VERSION, GET_MCCONF).
"""
import argparse
import os
import socket
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from testa_write import rama_in, plocka_paket  # noqa: E402

CMD_VESC_FWD = 50
COMM_FW_VERSION = 0
COMM_GET_MCCONF = 14
COMM_FORWARD_CAN = 34


class Tcp:
    def __init__(self):
        self.s = socket.create_connection(("127.0.0.1", 8300), timeout=5)
        self.buf = b""

    def fraga(self, bil, mal, inner, svar_cmd, tid=1.5):
        self.s.sendall(rama_in(bytes([bil, CMD_VESC_FWD, COMM_FORWARD_CAN, mal]) + inner))
        slut = time.time() + tid
        while time.time() < slut:
            self.s.settimeout(max(0.05, slut - time.time()))
            try:
                d = self.s.recv(4096)
            except socket.timeout:
                return None
            if not d:
                raise ConnectionError("Car_Client stängde anslutningen (annan klient ansluten?)")
            self.buf += d
            paket, self.buf = plocka_paket(self.buf)
            for p in paket:
                if len(p) >= 3 and p[1] == CMD_VESC_FWD and p[2] == svar_cmd:
                    return p[3:]
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bil", type=int, default=255)
    ap.add_argument("id", type=int, nargs="+")
    a = ap.parse_args()
    t = Tcp()
    ok = True
    for vid in a.id:
        fw = mc = None
        for _ in range(4):
            fw = fw or t.fraga(a.bil, vid, bytes([COMM_FW_VERSION]), COMM_FW_VERSION)
            mc = mc or t.fraga(a.bil, vid, bytes([COMM_GET_MCCONF]), COMM_GET_MCCONF, tid=2.5)
            if fw and mc:
                break
            time.sleep(0.3)
        if fw and len(fw) >= 2:
            namn = fw[2:].split(b"\0")[0].decode(errors="replace") if len(fw) > 2 else ""
            print("VESC %d: fw %d.%02d %s" % (vid, fw[0], fw[1], namn))
        else:
            print("VESC %d: ingen fw-version" % vid)
        if mc:
            open("vesc_conf_%d.bin" % vid, "wb").write(mc)
            print("VESC %d: mcconf %d byte, signatur 0x%08x -> vesc_conf_%d.bin"
                  % (vid, len(mc), struct.unpack(">I", mc[:4])[0], vid))
        else:
            print("VESC %d: inget mcconf-svar" % vid)
            ok = False
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
