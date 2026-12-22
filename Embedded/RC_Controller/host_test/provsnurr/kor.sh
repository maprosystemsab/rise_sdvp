#!/bin/sh
# Provar att nödstopp avbryter ett pågående provsnurr (motor_control.c). Tråden klipps ur den riktiga källfilen
# och körs mot en låtsasklocka. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
SRC=../../motor_control.c
{ grep "^static volatile .*m_test_spin" "$SRC"
  awk '/^static THD_FUNCTION\(test_spin_thread, arg\) \{/||/^bool motor_test_spin\(/||/^void motor_test_spin_avbryt\(/{p=1} p{print} p&&/^}/{p=0}' "$SRC"; } > "$T/klipp.c"
cp prov.c "$T"/
gcc -std=gnu99 -Wall -Wextra -o "$T/prov" "$T/prov.c"
"$T/prov"
