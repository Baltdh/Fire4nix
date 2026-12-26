#!/bin/bash
# Builds the Fire4Nix package for the R36H on an ARM64 Ubuntu 24.04 host (root).
# usage: build.sh OUTPUT_DIR [VERSION]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(mkdir -p "$1" && cd "$1" && pwd)"
version="${2:-$(date +%Y.%m.%d)}"
work="$(mktemp -d)"
root="$work/root"
trap 'rm -rf "$work"' EXIT
mirror="${MIRROR:-http://ports.ubuntu.com/ubuntu-ports}"

# 1. A small Ubuntu with WebKitGTK and nothing it would only recommend.
packages=(libwebkit2gtk-4.1-0 glib-networking ca-certificates fonts-dejavu-core fonts-noto-core
          bubblewrap xdg-dbus-proxy libegl-mesa0 libgl1-mesa-dri shared-mime-info tzdata)
debootstrap --variant=minbase --components=main,universe --include=ca-certificates noble "$root" "$mirror" >"$work/debootstrap.log" ||
  { tail -30 "$work/debootstrap.log"; exit 1; }
for suite in noble noble-updates noble-security; do
  echo "deb $mirror $suite main universe"
done >"$root/etc/apt/sources.list"
printf '#!/bin/sh\nexit 101\n' >"$root/usr/sbin/policy-rc.d"
chmod +x "$root/usr/sbin/policy-rc.d"
in_root() { chroot "$root" env DEBIAN_FRONTEND=noninteractive LC_ALL=C "$@"; }
in_root apt-get update -qq
in_root apt-get -y -qq dist-upgrade >/dev/null
in_root apt-get -y -qq install --no-install-recommends "${packages[@]}" >/dev/null

# 2. The browser, compiled on the host against the same release.
# shellcheck disable=SC2046
gcc -std=gnu11 -O2 -Wall -Wextra -Werror "$here/browser/fire4nix.c" -o "$root/usr/bin/fire4nix" \
  $(pkg-config --cflags --libs webkit2gtk-4.1) -lm
strip "$root/usr/bin/fire4nix"
install -Dm644 "$here/www/inicio.html" "$root/usr/share/fire4nix/inicio.html"
in_root dpkg-query -W >"$out/pacotes.txt"

# 3. The user, the mount points, and out goes everything that is never opened.
# Mesa stays: WebKit aborts without an EGL display, even when the CPU paints.
# Its software driver provides one without touching the console's Mali.
echo 'fire4nix:x:1000:1000::/home/fire4nix:/bin/false' >>"$root/etc/passwd"
echo 'fire4nix:x:1000:' >>"$root/etc/group"
echo 'hosts: files dns' >"$root/etc/nsswitch.conf"
echo '127.0.0.1 localhost' >"$root/etc/hosts"
mkdir -p "$root/home/fire4nix"
rm -f "$root/etc/resolv.conf" "$root/etc/localtime"
: >"$root/etc/resolv.conf"
cp "$root/usr/share/zoneinfo/America/Sao_Paulo" "$root/etc/localtime"
lib="$root/usr/lib/aarch64-linux-gnu"
rm -rf "$root"/var/{cache,lib/apt,lib/dpkg,log} "$root"/usr/share/{doc,man,info,lintian,perl,perl5,bash-completion,zoneinfo,icons} \
  "$root"/usr/lib/apt "$root"/usr/bin/perl* "$lib"/perl* "$lib"/libperl* \
  "$lib"/libvulkan* "$lib"/gstreamer-1.0 "$lib"/libicutest* "$lib"/libicutu*
mkdir -p "$root/var/cache" "$root/usr/share/icons"
find "$root/usr/share/locale" -mindepth 1 -maxdepth 1 ! -name 'pt*' -exec rm -rf {} +
# Noto brings hundreds of scripts; keep the ones a web page is likely to use.
find "$root/usr/share/fonts/truetype/noto" -type f ! -name 'NotoSans-*' ! -name 'NotoSansSymbols*' \
  ! -name 'NotoSansMath*' ! -name 'NotoSansArabic-*' ! -name 'NotoSansHebrew-*' ! -name 'NotoSansDevanagari-*' -delete
in_root fc-cache -f
missing="$(in_root sh -c 'ldd /usr/bin/fire4nix /usr/lib/aarch64-linux-gnu/webkit2gtk-4.1/WebKit*Process' | grep 'not found' || true)"
[ -z "$missing" ] || { echo "$missing"; exit 1; }

# 4. What goes on the card.
ports="$work/zip/roms/ports"
mkdir -p "$ports/fire4nix"
mksquashfs "$root" "$ports/fire4nix/fire4nix.squashfs" -comp zstd -Xcompression-level 19 -b 256K -noappend -quiet -no-progress
gcc -static -O2 -Wall -Wextra -Werror "$here/launcher/fire4nix-run.c" -o "$ports/fire4nix/fire4nix-run"
strip "$ports/fire4nix/fire4nix-run"
install -m755 "$here/launcher/Fire4Nix.sh" "$ports/Fire4Nix.sh"
echo "$version" >"$ports/fire4nix/versao.txt"
cp "$here/LEIA-ME.txt" "$ports/fire4nix/LEIA-ME.txt"
(cd "$ports" && sha256sum Fire4Nix.sh fire4nix/fire4nix-run fire4nix/fire4nix.squashfs >fire4nix/SHA256SUMS)
rm -f "$out/Fire4Nix-R36H.zip"
(cd "$work/zip" && zip -qr -0 "$out/Fire4Nix-R36H.zip" roms)
ls -l "$ports/fire4nix" "$out"
