#!/bin/sh
# Provar att autopilotens fartskala (`diff apfart`, m/s per duty) sparas och läses rätt ur styrkortets
# minne (conf_general.c, EEPROM 2003). Funktionerna klipps ur den riktiga källfilen och körs mot ett
# låtsas-EEPROM. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
SRC=../../conf_general.c
{ grep -E '^#define EEPROM_DIFF_APFART' "$SRC" || true
  awk '/^bool conf_general_diff_apfart\(/{p=1} p{print} p&&/^}/{p=0}' "$SRC"
  awk '/^bool conf_general_store_diff_apfart\(/{p=1} p{print} p&&/^}/{p=0}' "$SRC"; } > "$T/klipp.c"
cp prov.c "$T"/
gcc -std=gnu99 -Wall -Wextra -o "$T/prov" "$T/prov.c" -lm
"$T/prov"
