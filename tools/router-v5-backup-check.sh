#!/bin/sh
ls -ld /root/ts-v1.0.0-backup 2>/dev/null || echo no_existing_backup
df -k /overlay /tmp | cat
sha256sum /usr/bin/turing-screen /etc/config/turing-screen
