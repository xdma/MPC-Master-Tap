#!/bin/sh
# both.sh IP SECONDS PREFIX - records the MPC's own output samples and the Mac's USB input together, compares.
cd "$(dirname "$0")/.."
build/usbrec "MPC LIVE" $(($2 + 2)) 0 4 "$3.f32" & 
build/venv/bin/python tools/mpcdiag.py "$1" rec "$2" "$3.npy"; wait
build/venv/bin/python tools/compare.py "$3.npy" "$3.f32" 4
