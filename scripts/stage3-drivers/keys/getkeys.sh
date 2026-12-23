#!/system/bin/sh
# getkeys.sh - run on Android (adb shell su -c 'sh /data/local/tmp/getkeys.sh').
# Mounts the Windows volume read-only and pulls the caihongkeys logs to
# /data/local/tmp so adb pull can fetch them.
M=/data/local/tmp/mnt_winro
umount $M 2>/dev/null
mkdir -p $M
ntfs-3g -o ro /dev/block/sda17 $M || { echo MOUNT_FAIL; exit 1; }
echo "--- files ---"
ls -la "$M/Windows/caihongkeys.log" "$M/ca_log.txt" "$M/caihong/keys/" 2>&1
cp "$M/Windows/caihongkeys.log" /data/local/tmp/caihongkeys.log 2>/dev/null
cp "$M/caihong/keys/caihongkeys-helper.log" /data/local/tmp/caihongkeys-helper.log 2>/dev/null
cp "$M/ca_log.txt" /data/local/tmp/ca_log_cur.txt 2>/dev/null
umount $M
echo pulled
