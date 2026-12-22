#!/bin/sh
# Provar paketen mot Car_Client: att styrkortets paket (packet.c) kan läsas i andra änden i alla längder
# (packet.c mot sig själv, samma format som Linux/Car_Client/packet.cpp). Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
S=../..
# Källorna kopieras: annars hittar gcc den riktiga state_control.h (ChibiOS) före stubben.
cp "$S/packet.c" "$S/packet.h" "$S/crc.c" "$S/crc.h" prov.c stub/state_control.h "$T"/
gcc -std=gnu99 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -o "$T/prov" "$T/prov.c" "$T/packet.c" "$T/crc.c"
"$T/prov"

# Kortaste tillåtna paket för körkommandona (commands.c, kortaste_data) och att [id] ensamt kastas.
awk '/^static unsigned int kortaste_data\(/{p=1} p{print} p&&/^}/{p=0}' "$S/commands.c" > "$T/klipp.c"
awk '/^void commands_process_packet\(/{p=1} p&&/int id_ret = main_id/{exit} p{print}' "$S/commands.c" > "$T/borjan.c"
[ -s "$T/klipp.c" ] && [ -s "$T/borjan.c" ] || { echo "hittade inte funktionerna i commands.c"; exit 1; }
cp langd.c "$T"/
gcc -std=gnu99 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -fno-sanitize-recover=all -o "$T/langd" "$T/langd.c"
"$T/langd"
