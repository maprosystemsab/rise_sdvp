#!/bin/sh
# Provar USB-sändningens tidsgräns och Pi-vaktens matning (comm_usb.c, 31.9): läser Pi:n inte får en
# sändning vänta högst 0,1 s, sedan kastas paketen direkt tills kön töms. Funktionerna klipps ur den
# riktiga källfilen. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
grep "^#define USB_SKRIV_TIMEOUT_MS" ../../comm_usb.c > "$T/klipp.c" || { echo "FEL  ingen tidsgräns i comm_usb.c"; exit 1; }
awk '/^static void (process_packet|send_packet)\(.*\{|^static THD_FUNCTION\(serial_read_thread, arg\) \{/{p=1} p{print} p&&/^}/{p=0}' ../../comm_usb.c >> "$T/klipp.c"
cp prov.c "$T"/
gcc -std=gnu99 -Wall -Wextra -o "$T/prov" "$T/prov.c"
"$T/prov"
