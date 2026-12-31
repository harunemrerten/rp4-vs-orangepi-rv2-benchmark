#!/bin/bash
# Oyunu bir SD kart imajinin KOPYASINA kurar. root gerekmez, verilen imaj degismez.
#   tools/imaja_kur.sh rpi4 raspberrypi_4.img raspberrypi_4_oyun.img
#   tools/imaja_kur.sh rv2  orangepi_rv2_current_trimmed.img orangepi_rv2_oyun.img
# Once: tools/kart_icin_derle.sh <kart> <buildroot cikti klasoru>
# Gerekenler: e2fsprogs (debugfs, resize2fs), util-linux (sfdisk), rpi4 icin mtools
set -euo pipefail
export LC_ALL=C   # Turkce yerel ayar mtools ve benzerlerinde i harfini bozuyor
cd_ilk=$PWD
# 7" panel kendini tanitmasa da (EDID) 1024x600 modu listede olsun. Baska ekran icin: EKRAN_MODU= tools/imaja_kur.sh ...
ekran_modu=${EKRAN_MODU-video=HDMI-A-1:1024x600M@60}
# RV2 8 cekirdekli; Pi 4 ile esit olsun diye 4 cekirdekle acilir. Hepsi icin: CEKIRDEK=8
cekirdek=${CEKIRDEK:-4}
kart=${1:?kart adi: rpi4 ya da rv2}; girdi=$(realpath "${2:?kaynak imaj}"); cikti=$(realpath -m "${3:?olusacak imaj}")
cd "$(dirname "$0")/.."
paket=cikti/$kart
buyut_mb=${BUYUT_MB:-}      # kok bolume eklenecek alan; ilk kurulumda 256 (kayitlara yer), sonra 0
case $kart in rpi4|rv2) ;; *) echo "Bilinmeyen kart: $kart"; exit 1 ;; esac
[ -x "$paket/opt/testbench/testbench" ] || { echo "Once derleyin: tools/kart_icin_derle.sh $kart ..."; exit 1; }
[ "$girdi" != "$cikti" ] || { echo "Kaynak ve hedef ayni olamaz"; exit 1; }
[ ! -e "$cikti" ] || { echo "Hedef zaten var, uzerine yazmiyorum: $cikti"; exit 1; }
mimari=$(file -b "$paket/opt/testbench/testbench")
case "$kart:$mimari" in rpi4:*aarch64*|rv2:*RISC-V*) ;; *) echo "Paket bu kart icin degil: $mimari"; exit 1 ;; esac

gecici=$(mktemp -d "$(dirname "$cikti")/.imaja_kur.XXXXXX")
basarili=0
trap 'rm -rf "$gecici"; [ $basarili = 1 ] || rm -f "$cikti"' EXIT
echo "1/5 Imaj kopyalaniyor"
cp --reflink=auto --sparse=always "$girdi" "$cikti"

# Kok bolum: tablodaki son bolum
read -r no bas boy < <(sfdisk -J "$cikti" | python3 -c '
import json,sys
p=json.load(sys.stdin)["partitiontable"]["partitions"]
k=max(p,key=lambda x:x["start"]); print(len(p),k["start"],k["size"])')
kok=$gecici/kok.ext4
dd if="$cikti" of="$kok" bs=512 skip="$bas" count="$boy" iflag=fullblock conv=sparse status=none
var_mi() { debugfs -R "stat $1" "$kok" 2> /dev/null | grep -q '^Inode:'; }
if [ -z "$buyut_mb" ]; then buyut_mb=256; if var_mi /opt/testbench; then buyut_mb=0; fi; fi
ek=$((buyut_mb * 2048))
echo "2/5 Kok bolum ${buyut_mb} MB buyutuluyor"
e2fsck -fp "$kok" > /dev/null || [ $? -le 1 ]
truncate -s $(((boy + ek) * 512)) "$kok"
resize2fs "$kok" > /dev/null 2>&1

echo "3/5 Oyun yaziliyor"
komut=$gecici/komut
{
	for d in opt $(cd "$paket" && find opt/testbench -type d | sort); do
		var_mi "/$d" || echo "mkdir /$d"   # var olan klasore mkdir, debugfs'te kopuk inode birakiyor
	done
	(cd "$paket" && find opt etc -type f | sort) | while read -r f; do
		mod=0100644; [ -x "$paket/$f" ] && mod=0100755
		if var_mi "/$f"; then echo "rm /$f"; fi
		echo "write $paket/$f /$f"
		echo "sif /$f mode $mod"; echo "sif /$f uid 0"; echo "sif /$f gid 0"
	done
} > "$komut"
if [ "$kart" = rv2 ]; then
	env=/boot/orangepiEnv.txt
	debugfs -R "dump $env $gecici/env" "$kok" 2> /dev/null
	[ -s "$gecici/env" ] || { echo "$env bulunamadi"; exit 1; }
	# extraargs: eski maxcpus/video degerleri cikar, yenileri ekle; satirin geri kalani korunur
	eski=$(sed -n 's/^extraargs=//p' "$gecici/env" | tr ' ' '\n' | grep -vE '^(maxcpus=|video=HDMI-A-1:|$)' | tr '\n' ' ' || true)
	sed -i '/^extraargs=/d' "$gecici/env"
	printf 'extraargs=%s\n' "$(echo $eski maxcpus=$cekirdek $ekran_modu)" >> "$gecici/env"
	printf 'rm %s\nwrite %s %s\nsif %s mode 0100644\nsif %s uid 0\nsif %s gid 0\n' "$env" "$gecici/env" "$env" "$env" "$env" "$env" >> "$komut"
fi
debugfs -w -f "$komut" "$kok" > "$gecici/debugfs.log" 2>&1

echo "4/5 Yazilanlar denetleniyor"
e2fsck -fn "$kok" > "$gecici/fsck.log" 2>&1 || { cat "$gecici/fsck.log"; exit 1; }
mkdir "$gecici/geri"
debugfs -R "rdump /opt/testbench $gecici/geri" "$kok" 2> /dev/null
debugfs -R "dump /etc/init.d/S99testbench $gecici/S99" "$kok" 2> /dev/null
for d in assets config testbench; do diff -r "$paket/opt/testbench/$d" "$gecici/geri/testbench/$d"; done
cmp "$paket/etc/init.d/S99testbench" "$gecici/S99"
if [ -s "$gecici/env" ]; then debugfs -R "dump /boot/orangepiEnv.txt $gecici/env2" "$kok" 2> /dev/null; cmp "$gecici/env" "$gecici/env2"; fi

truncate -s $(((bas + boy + ek) * 512)) "$cikti"
dd if="$kok" of="$cikti" bs=512 seek="$bas" conv=notrunc,sparse status=none
# sparse yazmada atlanan sifir bloklar eski veriyle kalmasin diye karsilastir, gerekirse tam yaz
cmp -s "$kok" <(tail -c +$((bas * 512 + 1)) "$cikti") || dd if="$kok" of="$cikti" bs=512 seek="$bas" conv=notrunc status=none
echo ", +" | sfdisk --no-reread --no-tell-kernel -q -N "$no" "$cikti"

if [ "$kart" = rpi4 ]; then
	echo "5/5 config.txt: ekran (KMS) ve kulaklik cikisi aciliyor"
	fat=$cikti@@$(sfdisk -J "$cikti" | python3 -c 'import json,sys; print(min(p["start"] for p in json.load(sys.stdin)["partitiontable"]["partitions"])*512)')
	mcopy -n -i "$fat" ::config.txt "$gecici/config.txt"
	# Satir sirasi onemli: varsa eski satirlarimizi cikar, blogu sona topluca yaz
	grep -vE '^([[:space:]]*#|[[:space:]]*$)' board/rpi4_config_ek.txt > "$gecici/ek"
	grep -vxF -f "$gecici/ek" "$gecici/config.txt" > "$gecici/config.yeni"
	cat "$gecici/ek" >> "$gecici/config.yeni"
	mv "$gecici/config.yeni" "$gecici/config.txt"
	mcopy -o -i "$fat" "$gecici/config.txt" ::config.txt
	mtype -i "$fat" ::config.txt | grep -q vc4-kms-v3d
	if [ -n "$ekran_modu" ]; then
		mcopy -n -i "$fat" ::cmdline.txt "$gecici/cmdline.txt"
		if ! grep -q 'video=HDMI-A-1:' "$gecici/cmdline.txt"; then
			sed -i "1s|[[:space:]]*\$| $ekran_modu|" "$gecici/cmdline.txt"   # tek satir kalmali
			mcopy -o -i "$fat" "$gecici/cmdline.txt" ::cmdline.txt
		fi
	fi
else
	echo "5/5 orangepiEnv.txt: $(grep ^extraargs= "$gecici/env")"
fi
basarili=1
cd "$cd_ilk"
echo "Hazir: $cikti"
echo "Karta yazmak icin (sdX yerine kendi kartiniz):  sudo dd if=\"$cikti\" of=/dev/sdX bs=4M conv=fsync,nocreat status=progress"
