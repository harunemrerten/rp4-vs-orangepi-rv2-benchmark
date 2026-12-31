#!/bin/bash
# Oyunu bir Buildroot cikti klasorunun arac zinciriyle derler ve kurulabilir paketi hazirlar.
#   tools/kart_icin_derle.sh rpi4 ~/trials/buildroot/buildroot-2026.08.1/output_rpi4
#   tools/kart_icin_derle.sh rv2  ~/trials/buildroot/buildroot-2026.08.1/output_riscv_rootfsonly
# Sonuc: cikti/<kart>/  (opt/testbench + etc/init.d/S99testbench) - Buildroot overlay'i olarak da kullanilabilir.
set -euo pipefail
export LC_ALL=C   # Turkce yerel ayar mtools ve benzerlerinde i harfini bozuyor
cd "$(dirname "$0")/.."
kart=${1:?kart adi: rpi4 ya da rv2}
br=$(realpath "${2:?Buildroot cikti klasoru}")
tc=$br/host/share/buildroot/toolchainfile.cmake
[ -f "$tc" ] || { echo "Arac zinciri bulunamadi: $tc"; exit 1; }

cmake -S . -B "build-$kart" -DCMAKE_TOOLCHAIN_FILE="$tc" -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "build-$kart" -j"$(nproc)"

hedef=cikti/$kart
rm -rf "$hedef"
mkdir -p "$hedef/opt/testbench" "$hedef/etc/init.d"
cp -r assets config "$hedef/opt/testbench/"
cp "build-$kart/testbench" "$hedef/opt/testbench/"
strip=$(sed -n 's/^CMAKE_STRIP:[^=]*=//p' "build-$kart/CMakeCache.txt")
[ -x "$strip" ] && "$strip" "$hedef/opt/testbench/testbench"
install -m755 board/S99testbench "$hedef/etc/init.d/S99testbench"
file "$hedef/opt/testbench/testbench" | cut -d, -f1-2
du -sh "$hedef"
