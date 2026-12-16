#!/usr/bin/env bash
# Build a pinned, non-setuid AArch64 Bubblewrap for the immutable ROCKNIX SDK.
# Build/provenance gate only; this does not prove userns policy on R36H.
set -euo pipefail
usage(){ echo "Usage: $0 --sdk-root DIR --stage DIR --output DIR" >&2; exit 64; }
sdk= stage= output=
while (($#)); do
  case "$1" in
    --sdk-root) (($# >= 2)) || usage; sdk=$2; shift 2 ;;
    --stage) (($# >= 2)) || usage; stage=$2; shift 2 ;;
    --output) (($# >= 2)) || usage; output=$2; shift 2 ;;
    *) usage ;;
  esac
done
[[ -n "$sdk" && -n "$stage" && -n "$output" ]] || usage
sdk=$(realpath "$sdk"); stage=$(realpath "$stage")
mkdir -p "$output"; output=$(realpath "$output")
cc="$sdk/bin/aarch64-rocknix-linux-gnu-gcc"
ar="$sdk/bin/aarch64-rocknix-linux-gnu-ar"
ranlib="$sdk/bin/aarch64-rocknix-linux-gnu-ranlib"
strip="$sdk/bin/aarch64-rocknix-linux-gnu-strip"
sysroot="$sdk/aarch64-rocknix-linux-gnu/sysroot"
for tool in "$cc" "$ar" "$ranlib" "$strip"; do [[ -x "$tool" ]] || { echo "MISSING_TARGET_TOOL=$tool" >&2; exit 10; }; done
[[ -d "$sysroot/usr/include" && -d "$stage/usr" ]] || { echo 'MISSING_ROCKNIX_SYSROOT_OR_STAGE' >&2; exit 11; }
[[ "$("$cc" -dumpmachine)" == aarch64-rocknix-linux-gnu ]] || exit 12
work="$output/work"; rootfs="$output/rootfs"
mkdir -p "$work/downloads" "$work/src" "$work/build" "$rootfs"
libcap_archive="$work/downloads/libcap-2.76.tar.xz"
bwrap_archive="$work/downloads/bubblewrap-0.13.1.tar.xz"
curl -fL --retry 3 'https://www.kernel.org/pub/linux/libs/security/linux-privs/libcap2/libcap-2.76.tar.xz' -o "$libcap_archive"
echo '629da4ab29900d0f7fcc36227073743119925fd711c99a1689bbf5c9b40c8e6f  '"$libcap_archive" | sha256sum -c -
curl -fL --retry 3 'https://github.com/containers/bubblewrap/releases/download/v0.13.1/bubblewrap-0.13.1.tar.xz' -o "$bwrap_archive"
echo '0e85c8702248b8dd64144f594147553650cdd0e4c951690345faace79c217c4d  '"$bwrap_archive" | sha256sum -c -
tar -xJf "$libcap_archive" -C "$work/src"
tar -xJf "$bwrap_archive" -C "$work/src"
libcap_src="$work/src/libcap-2.76"; bwrap_src="$work/src/bubblewrap-0.13.1"
[[ -d "$libcap_src/libcap" && -f "$bwrap_src/meson.build" ]] || exit 13
# Match ROCKNIX's pinned libcap 2.76 target recipe.
(
  cd "$libcap_src"
  make -C libcap CC="$cc" AR="$ar" RANLIB="$ranlib" \
    CFLAGS='-O2 -fPIC' BUILD_CC="cc" \
    BUILD_CFLAGS="-O2 -I$libcap_src/libcap/include" \
    PAM_CAP=no lib=/lib USE_GPERF=no libcap.pc libcap.a
)
mkdir -p "$stage/usr/lib/pkgconfig" "$stage/usr/include/sys"
install -m 0644 "$libcap_src/libcap/libcap.a" "$stage/usr/lib/libcap.a"
install -m 0644 "$libcap_src/libcap/libcap.pc" "$stage/usr/lib/pkgconfig/libcap.pc"
install -m 0644 "$libcap_src/libcap/include/sys/capability.h" "$stage/usr/include/sys/capability.h"
export PKG_CONFIG_PATH=''
export PKG_CONFIG_SYSROOT_DIR="$stage"
export PKG_CONFIG_LIBDIR="$stage/usr/lib/pkgconfig:$stage/usr/share/pkgconfig:$sysroot/usr/lib/pkgconfig:$sysroot/usr/share/pkgconfig"
pkg-config --exists libcap
pkg-config --cflags --libs libcap
# Do not compile out syscall fallbacks unless target headers expose both calls.
header_macros="$("$cc" --sysroot="$sysroot" -dM -E -include asm/unistd.h - </dev/null)"
grep -q '^#define __NR_openat2 ' <<<"$header_macros"
grep -q '^#define __NR_mount_setattr ' <<<"$header_macros"
cross="$work/rocknix-aarch64.ini"
cat > "$cross" <<EOF
[binaries]
c = '$cc'
ar = '$ar'
strip = '$strip'
'pkg-config' = '$(command -v pkg-config)'
[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'aarch64'
endian = 'little'
[properties]
sys_root = '$sysroot'
pkg_config_libdir = ['$stage/usr/lib/pkgconfig', '$stage/usr/share/pkgconfig', '$sysroot/usr/lib/pkgconfig', '$sysroot/usr/share/pkgconfig']
needs_exe_wrapper = true
[built-in options]
c_args = ['--sysroot=$sysroot']
c_link_args = ['--sysroot=$sysroot']
EOF
meson setup "$work/build/bubblewrap" "$bwrap_src" --cross-file "$cross" \
  --prefix=/usr --bindir=bin --libexecdir=lib \
  -Dselinux=disabled -Dtests=false -Dman=disabled \
  -Dbash_completion=disabled -Dzsh_completion=disabled \
  -Ddebug_logging=false -Dassume_kernel=6.12.79
meson compile -C "$work/build/bubblewrap" -v
DESTDIR="$rootfs" meson install -C "$work/build/bubblewrap"
bwrap="$rootfs/usr/bin/bwrap"
[[ -s "$bwrap" ]] || { echo 'BWRAP_INSTALL_MISSING' >&2; exit 20; }
readelf -h "$bwrap" | grep -Eq 'Class:[[:space:]]+ELF64'
readelf -h "$bwrap" | grep -Eq 'Machine:[[:space:]]+AArch64'
readelf -h "$bwrap" | grep -Eq "Data:.*little endian"
! readelf -d "$bwrap" | grep -Eq '\((RPATH|RUNPATH)\)'
! readelf --dyn-syms "$bwrap" | grep -Eq 'UND.*cap_(get|set|clear|compare)'
mode=$(stat -c '%a' "$bwrap")
(( (8#$mode & 04000) == 0 )) || { echo 'SETUID_BWRAP_FORBIDDEN' >&2; exit 21; }
"$bwrap" --version | tee "$output/BWRAP-VERSION.txt"
cat > "$output/BUILD-REPORT.txt" <<EOF
BUBBLEWRAP_VERSION=0.13.1
BUBBLEWRAP_SOURCE_SHA256=0e85c8702248b8dd64144f594147553650cdd0e4c951690345faace79c217c4d
LIBCAP_VERSION=2.76
LIBCAP_SOURCE_SHA256=629da4ab29900d0f7fcc36227073743119925fd711c99a1689bbf5c9b40c8e6f
ROCKNIX_KERNEL_PACKAGE_VERSION=6.12.79
ROCKNIX_TOOLCHAIN_TRIPLE=aarch64-rocknix-linux-gnu
BUBBLEWRAP_ASSUME_KERNEL=6.12.79
BUBBLEWRAP_SELINUX=disabled
BUBBLEWRAP_TESTS=not_run_cross_build
BUBBLEWRAP_SETUID=disabled
BUBBLEWRAP_ELF=AARCH64_VERIFIED
BUBBLEWRAP_RUNTIME_USERNS_TEST=NOT_RUN
BUBBLEWRAP_R36H_HARDWARE_TEST=NOT_RUN
BUBBLEWRAP_INTEGRATED_WITH_WPE=NO
EOF
(cd "$rootfs" && find . -type f -print0 | sort -z | xargs -0 sha256sum > "$output/SHA256SUMS.txt")
echo 'BUBBLEWRAP_ROCKNIX_AARCH64_BUILD=PASS_STATIC_ELF_ONLY'
