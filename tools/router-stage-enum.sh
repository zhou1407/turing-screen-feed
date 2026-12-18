#!/bin/sh
D=/tmp/turing-screen-stage
echo "=== staged files ==="; ls -l "$D"; wc -c "$D"/*
echo "=== remote sha256 ==="; sha256sum "$D/turing-screen"
echo "=== version ==="; "$D/turing-screen" --version
echo "=== list-ifaces ==="; "$D/turing-screen" --list-ifaces
echo "=== list-temps ==="; "$D/turing-screen" --list-temps
echo "=== exit codes done ==="