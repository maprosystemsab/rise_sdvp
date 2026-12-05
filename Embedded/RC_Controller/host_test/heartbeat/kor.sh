#!/bin/sh
# Provar heartbeat-tiden (timeout.c, timeout_heartbeat_ms): inställningen i sekunder blir en tid i ms inom
# 0,5–3 s, och 0 eller ett trasigt värde stänger aldrig av vakten (riskanalysen F3, åtgärd A4 2026-12-05).
# Funktionen klipps ur den riktiga källfilen. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
awk '$0 ~ "^systime_t timeout_heartbeat_ms\\(" {p=1} p{print} p&&/^}/{p=0}' ../../timeout.c > "$T/klipp.c"
[ -s "$T/klipp.c" ] || { echo "hittade inte timeout_heartbeat_ms"; exit 1; }
cp prov.c "$T"/
gcc -std=gnu99 -Wall -Wextra -o "$T/prov" "$T/prov.c" -lm
"$T/prov"
