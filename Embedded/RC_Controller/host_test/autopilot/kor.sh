#!/bin/sh
# Provkör 30.33-rättningarna på datorn: tid utan ST2MS-överslag (tid.h), vilka kommandon
# som nollställer heartbeat (hjartslag.h), vinkelstyrningens dödband (styr_logik.h) och
# autopilotens målpunkt/ruttslut (ap_geometri.c). Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
gcc -std=gnu99 -Wall -Wextra -Istub -I../.. -o "$T/prov" prov.c ../../ap_geometri.c -lm
"$T/prov"
rm -rf "$T"
