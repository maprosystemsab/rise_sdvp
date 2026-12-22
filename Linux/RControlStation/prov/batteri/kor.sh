#!/bin/sh
# Provar statusrutans förbrukning och batteriprocent (vehicledata.cpp) när elverket laddat. Kör den riktiga
# klassen i en tillfällig hemkatalog (körloggen hamnar där). Ingen robot behövs.  ./kor.sh
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
S=../..
PC="$(pkg-config --cflags Qt6Core Qt6Gui)"
MOC="$(pkg-config --variable=libexecdir Qt6Core)/moc"
[ -x "$MOC" ] || MOC="$(qmake6 -query QT_INSTALL_LIBEXECS)/moc"
"$MOC" "$S/vehicledata.h" -o "$T/moc.cpp"
g++ -std=c++17 -fPIC -w -I"$S" $PC -o "$T/prov" prov.cpp "$S/vehicledata.cpp" "$T/moc.cpp" $(pkg-config --libs Qt6Core Qt6Gui)
HOME="$T" XDG_CONFIG_HOME="$T" "$T/prov"
