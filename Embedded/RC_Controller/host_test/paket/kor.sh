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
