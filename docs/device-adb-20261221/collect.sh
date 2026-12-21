#!/system/bin/sh
echo "===== BASIC ====="
date; uptime; getprop ro.product.model; getprop ro.build.display.id; getprop ro.boot.slot_suffix; getprop ro.boot.verifiedbootstate
echo "===== PARTITIONS by-name ====="
ls -l /dev/block/by-name/ | awk '{print $9, $10, $11}'
echo "===== BLKID ====="
blkid 2>/dev/null | grep -E 'sda|sde|sdf' | sort
echo "===== sda sizes (MB) ====="
for p in /sys/block/sda/sda*; do n=$(basename $p); sz=$(cat $p/size 2>/dev/null); echo "$n $((sz/2048))MB"; done
echo "===== sda17 first bytes ====="
dd if=/dev/block/sda17 bs=512 count=1 2>/dev/null | od -Ax -tx1 | head -2
echo "===== DT soc nodes ====="
ls /proc/device-tree/soc/ 2>/dev/null
echo "===== DT chosen ====="
ls /proc/device-tree/chosen/ 2>/dev/null | head -30
echo "===== KGSL ====="
ls /sys/class/kgsl/ 2>/dev/null; ls -l /sys/class/kgsl/kgsl-3d0/ 2>/dev/null | head -30
cat /sys/class/kgsl/kgsl-3d0/gpu_model 2>/dev/null; cat /sys/class/kgsl/kgsl-3d0/gpu_available_frequencies 2>/dev/null
echo "===== DRM ====="
ls /sys/class/drm/ 2>/dev/null; for c in /sys/class/drm/card*/device/uevent; do echo "--$c"; cat $c 2>/dev/null; done
echo "===== SOUND ====="
cat /proc/asound/cards 2>/dev/null; ls /sys/class/sound/ 2>/dev/null
echo "===== I2C ====="
ls /sys/bus/i2c/devices/ 2>/dev/null; for d in /sys/bus/i2c/devices/*/name; do echo "$d: $(cat $d 2>/dev/null)"; done
echo "===== SPI ====="
ls /sys/bus/spi/devices/ 2>/dev/null; for d in /sys/bus/spi/devices/*/modalias; do echo "$d: $(cat $d 2>/dev/null)"; done
echo "===== BT ====="
ls /sys/class/bluetooth/ 2>/dev/null; ls /sys/bus/platform/devices/ 2>/dev/null | grep -i -E 'bt|kiwi|wcn|uart|serial' | head -30
echo "===== NET ====="
ls /sys/class/net/ 2>/dev/null; for n in /sys/class/net/*; do echo "$n: $(cat $n/address 2>/dev/null)"; done
echo "===== PCI ====="
for p in /sys/bus/pci/devices/*; do echo "$p vendor=$(cat $p/vendor 2>/dev/null) device=$(cat $p/device 2>/dev/null) class=$(cat $p/class 2>/dev/null)"; done
echo "===== INPUT ====="
cat /proc/bus/input/devices 2>/dev/null | grep -E '^I:|^N:|^P:|^S:' | head -80
echo "===== FIRMWARE GPU/BT/AUDIO ====="
ls /vendor/firmware/ 2>/dev/null | grep -i -E 'gen709|gmu|zap|sqe|a740|a750|adreno|wlan|bdwlan|qwlan|btfm|htbtfw|htnv|tplg|wcd|aw88|adsp' | head -60
ls /vendor/firmware_mnt/image/ 2>/dev/null | head -40
echo "===== MODULES ====="
ls /vendor/lib/modules/ 2>/dev/null | head -80
echo "===== DT GPU/touch/bt/audio compat grep ====="
for n in /proc/device-tree/soc/*; do nm=$(basename $n); c=$(cat $n/compatible 2>/dev/null | tr '\0' ' '); case "$nm" in *kgsl*|*smmu*|*mdss*|*spi*|*dwc-usb*|*bt_kiwi*|*wcd*|*wsa*|*qup*|*pcie*|*pci*|*pil-patcher*|*remoteproc*) echo "$nm :: $c";; esac; done
echo "===== dtbo/by-name ====="
ls -l /dev/block/by-name/ | grep -E 'dtbo|boot|vendor_boot|uefi|esp|windows|bluetooth'
echo "===== DONE ====="
