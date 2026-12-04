#!/bin/sh
# Provar att autopilotens gas går till maskinens EGNA drivmotorer (de som står i inställningarna) och inte
# till de inbyggda numren VESC_LEFT/VESC_RIGHT (28/36). Felet hittades på FMV 1 den 3/12-2026: drivmotorerna
# 125 och 94 stod på aktivitet 10, autopiloten styrde men hjulen stod still. Funktionerna klipps ur den
# riktiga källfilen (motor_control.c) och körs mot låtsasmotorer. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
SRC=../../motor_control.c
klipp() { awk -v f="$1" '$0 ~ "^(static )?(bool|void|int) " f "\\(.*\\{[ \t]*$" {p=1} p{print} p&&/^}/{p=0}' "$SRC"; }
{ for f in har_aktivitet sidor_konfigurerade ap_duty_till_drivmotorer ap_fart motor_nodstopp motor_ap_stoppad; do klipp $f; done; } > "$T/klipp.c"
cp prov.c "$T"/
gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -o "$T/prov" "$T/prov.c" -lm
"$T/prov"
