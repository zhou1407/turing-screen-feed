for x in base64 sha256sum md5sum wc stat tar install cmp od hexdump; do printf '%s: ' "$x"; command -v "$x" || echo missing; done
printf 'aGkK' | base64 -d 2>&1 || true
base64 --help 2>&1 | head -3