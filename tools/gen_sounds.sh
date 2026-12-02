#!/bin/sh
# TyFMCGFX 1.6.9: rebuild package/files/TyFMCGFX/sounds/*.ogg from the built-in synthesizer (needs g++ and ffmpeg with libvorbis)
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
g++ -std=c++17 -O2 -Icommon tools/gen_sounds.cpp -o "$T/gen"
"$T/gen" "$T"
mkdir -p package/files/TyFMCGFX/sounds
for n in click select back open close; do ffmpeg -y -loglevel error -i "$T/$n.wav" -c:a libvorbis -q:a 5 "package/files/TyFMCGFX/sounds/$n.ogg"; done
ls -la package/files/TyFMCGFX/sounds
rm -rf "$T"
