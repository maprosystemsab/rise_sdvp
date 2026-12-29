#!/bin/sh
# Provar lidarstoppets "autopiloten fortsätter av sig själv" (hinderTick/hinderFilter i carclient.cpp): den
# får aldrig starta autopiloten efter ett STOPP eller när rutten är klar. Funktionerna klipps ur den riktiga
# källfilen och körs mot en låtsasklass med lidarfilen i en tillfällig mapp. Ingen hårdvara behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
SRC=../../carclient.cpp
klipp() { awk -v f="$1" '$0 ~ "^(void|bool) CarClient::" f "\\(" {p=1} p{print} p&&/^}/{p=0}' "$SRC"; }
{ klipp hinderTick; klipp hinderFilter; klipp apLageMottaget; } \
  | sed -e "s#/etc/robotd/lidarstopp#$T/lidarstopp#; s#/run/lidar#$T/lidar#; s#/tmp/lidarstopp_status#$T/status#g" > "$T/klipp.cpp"
grep -q "::hinderTick" "$T/klipp.cpp" && grep -q "::hinderFilter" "$T/klipp.cpp" || { echo "hittade inte funktionerna i $SRC"; exit 1; }
grep -q "::apLageMottaget" "$T/klipp.cpp" && DEF=-DHAR_APLAGE || DEF=
cp prov.cpp "$T"/
g++ -std=c++17 -fPIC -w $DEF -DMAPP="\"$T\"" -o "$T/prov" "$T/prov.cpp" $(pkg-config --cflags --libs Qt6Core)
"$T/prov"
