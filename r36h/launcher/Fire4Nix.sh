#!/bin/bash
# Fire4Nix for the ROCKNIX Ports menu.
# Copy this file and the "fire4nix" folder to roms/ports.
here="$(cd "$(dirname "$0")" && pwd)/fire4nix"
log="$here/ultimo-log.txt"
image="$here/fire4nix.squashfs"

# The profile needs Linux permissions, which the FAT/exFAT card does not keep.
profile="${FIRE4NIX_PROFILE:-/storage/.local/share/fire4nix}"
helper="$(mktemp /tmp/fire4nix-run.XXXXXX)" || exit 70
trap 'rm -f "$helper"' EXIT

{
  echo "Fire4Nix $(cat "$here/versao.txt" 2>/dev/null)"
  date
  uname -srm
  grep -E '^(OS_VERSION|HW_DEVICE)=' /etc/os-release 2>/dev/null
  if [ ! -f "$image" ]; then
    echo "Falta o arquivo fire4nix/fire4nix.squashfs em roms/ports."
    code=66
  elif ! mkdir -p "$profile" || ! cp "$here/fire4nix-run" "$helper" || ! chmod 700 "$helper"; then
    echo "Sem espaco ou permissao para preparar o navegador."
    code=73
  else
    "$helper" "$image" "$profile" "$@"
    code=$?
  fi
  echo "codigo de saida: $code"
} >"$log" 2>&1
cat "$log"
exit "$code"
