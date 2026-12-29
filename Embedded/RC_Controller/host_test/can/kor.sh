#!/bin/sh
# Provar att trasiga CAN-ramar kastas (comm_can.c): ram_ok och buffertpaketen klipps ur den riktiga källfilen
# och körs med AddressSanitizer mot alla längder (DLC 0-15) och alla startindex. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
SRC=../../comm_can.c
awk '/^static bool ram_ok\(/{p=1} p{print} p&&/^}/{p=0}' "$SRC" > "$T/ramok.c"
awk '/case CAN_PACKET_FILL_RX_BUFFER:$/&&/^\t\t\t\tcase/{p=1} /^\t\t\t\tcase CAN_PACKET_STATUS:/{p=0} p{print}' "$SRC" > "$T/block.c"
[ -s "$T/block.c" ] || { echo "hittade inte buffertpaketen i $SRC"; exit 1; }
[ -s "$T/ramok.c" ] || echo 'static bool ram_ok(CANRxFrame *r) { (void)r; return true; }' > "$T/ramok.c"
cp prov.c "$T"/
gcc -std=gnu99 -g -Wall -Wextra -Wno-unused-but-set-variable -Wno-stringop-overflow -fsanitize=address,undefined -fno-sanitize-recover=all -o "$T/prov" "$T/prov.c"
"$T/prov"
