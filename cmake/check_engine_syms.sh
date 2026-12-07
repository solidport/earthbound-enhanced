#!/bin/sh
# Fails if engine.elf needs a function that launcher 3 does not provide (see
# cmake/launcher3_syms.txt). Usage: check_engine_syms.sh <nm> <engine.elf>

need=$("$1" -u "$2" | awk '$1=="U"{print $2}' | sort -u)
have=$(grep -v '^#' "$(dirname "$0")/launcher3_syms.txt" | sort -u)
missing=$(printf '%s\n' "$need" | while read s; do [ -n "$s" ] && ! printf '%s\n' "$have" | grep -qxF "$s" && echo "$s"; done; true)
if [ -n "$missing" ]; then
  echo "engine.elf needs functions launcher 3 lacks (declare them weak and check for NULL):"
  echo "$missing"
  exit 1
fi
echo "engine.elf runs on launcher 3 and later"
