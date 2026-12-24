#!/system/bin/sh
# gettouch.sh - run on Android: pull the touch test logs from the Windows volume.
M=/data/local/tmp/mnt_winro
umount $M 2>/dev/null
mkdir -p $M
ntfs-3g -o ro /dev/block/sda17 $M || { echo WIN_MOUNT_FAIL; exit 1; }
echo "--- files ---"
ls -la "$M/ca_log.txt" "$M/Windows/caihongtouch.log" "$M/Windows/caihongkeys.log" "$M/caihongtouch/" 2>&1
cp "$M/ca_log.txt" /data/local/tmp/ca_log_cur.txt 2>/dev/null
cp "$M/Windows/caihongtouch.log" /data/local/tmp/caihongtouch.log 2>/dev/null
cp "$M/ca_dev.txt" /data/local/tmp/ca_dev_cur.txt 2>/dev/null
cp "$M/ca_drv.txt" /data/local/tmp/ca_drv_cur.txt 2>/dev/null
cp "$M/Windows/caihongkeys.log" /data/local/tmp/caihongkeys.log 2>/dev/null
cp "$M/caihong/keys/caihongkeys-helper.log" /data/local/tmp/caihongkeys-helper.log 2>/dev/null
umount $M
# ESP channel (FAT32, survives hard crash): touch markers + deploy record
ME=/data/local/tmp/mnt_espro
umount $ME 2>/dev/null
mkdir -p $ME
if mount -t vfat -o ro /dev/block/by-name/esp $ME 2>/dev/null; then
  echo "--- ESP caihong ---"
  ls -la "$ME/caihong/" 2>&1
  cp "$ME/caihong/touch-deploy.txt" /data/local/tmp/ 2>/dev/null
  cp "$ME/caihong/touch-log.txt" /data/local/tmp/ 2>/dev/null
  cp "$ME/caihong/ca_log.txt" /data/local/tmp/ 2>/dev/null
  umount $ME
else
  echo ESP_MOUNT_FAIL
fi
echo pulled
