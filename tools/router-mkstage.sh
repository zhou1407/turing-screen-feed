#!/bin/sh
set -eu
D=/tmp/turing-screen-stage
if [ -e "$D" ]; then echo "staging path already exists: $D"; ls -ld "$D"; exit 3; fi
mkdir -p "$D"
echo "created $D"