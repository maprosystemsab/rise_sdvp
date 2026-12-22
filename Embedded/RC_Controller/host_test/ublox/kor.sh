#!/bin/sh
# Provar att ett trasigt längdfält från GPS-mottagaren (tappat tecken på serieporten) inte skriver utanför
# bufferten (ublox.c). Tråden klipps ur den riktiga källfilen och körs med AddressSanitizer.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
SRC=../../ublox.c
{ grep -E "^#define (LINE|UBX)_BUFFER_SIZE" "$SRC"
  awk '/^typedef struct \{/{b="";p=1} p{b=b $0 "\n"} p&&/^\} /{if(/decoder_state;/)printf "%s",b;p=0}' "$SRC"
  echo "static decoder_state m_decoder_state;"
  awk '/^static THD_FUNCTION\(process_thread, arg\) \{/{p=1} p{print} p&&/^}/{p=0}' "$SRC"; } > "$T/klipp.c"
cp prov.c "$T"/
gcc -std=gnu99 -g -Wall -Wextra -Wno-clobbered -fsanitize=address,undefined -fno-sanitize-recover=all -o "$T/prov" "$T/prov.c"
"$T/prov"
