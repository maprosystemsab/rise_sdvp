#!/bin/sh
# Provar nödstoppsspärren på MP101:s DI1 (nodstopp_di.c): vilka kommandon som spärras och vad som släpper
# spärren. Sedan 2026-12-05 (riskanalysen F2, åtgärd A1) släpps spärren BARA av ÅTERSTÄLL (CMD_EMERGENCY_STOP,
# 76), inte längre av "fart 0" eller spaken i mitten. Funktionen klipps ur den riktiga källfilen och körs mot
# låtsaskommandon. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
SRC=../../nodstopp_di.c
awk '/^static (bool vesc_ar_lasning|unsigned int nasta_ord|bool terminal_vesc_sparras)\(/||/^bool nodstopp_di_sparrar\(/ {p=1} p{print} p&&/^}/{p=0}' "$SRC" > "$T/klipp.c"
[ -s "$T/klipp.c" ] || { echo "hittade inte nodstopp_di_sparrar i $SRC"; exit 1; }
cp prov.c "$T"/
gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -o "$T/prov" "$T/prov.c"
"$T/prov"

# Tråden: stopp först, även när USB är blockerat.
awk '/^static void (skicka_lage|satt_lage|stoppa)\(/||/^static THD_FUNCTION\(nodstopp_thread, arg\) \{/{p=1} p{print} p&&/^}/{p=0}' "$SRC" > "$T/trad_klipp.c"
cp trad.c "$T"/
gcc -std=gnu99 -Wall -Wextra -Wno-clobbered -Wno-unused-function -o "$T/trad" "$T/trad.c"
"$T/trad"
