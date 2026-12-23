#!/system/bin/sh
# putkeys.sh - run on Android (adb shell su -c 'sh /data/local/tmp/putkeys.sh').
# Installs the caihongkeys driver + helper into the Windows volume (sda17) and
# swaps the Administrator Startup script to ca10.cmd. Files are expected under
# /data/local/tmp/keys/ (caihongkeys.sys/.exe/.ini, caihongkeys-test.cer, ca10.cmd).
M=/data/local/tmp/mnt_winrw
umount /data/local/tmp/mnt_winro 2>/dev/null
umount $M 2>/dev/null
ntfsfix -d /dev/block/sda17 2>&1 | tail -1
mkdir -p $M
ntfs-3g -o big_writes /dev/block/sda17 $M || { echo MOUNT_FAIL; exit 1; }

K=/data/local/tmp/keys
mkdir -p "$M/caihong/keys"
cp $K/caihongkeys.sys "$M/Windows/System32/drivers/caihongkeys.sys" || echo cp_sys_fail
cp $K/caihongkeys.exe "$M/caihong/keys/caihongkeys.exe" || echo cp_exe_fail
cp $K/caihongkeys.ini "$M/caihong/keys/caihongkeys.ini" || echo cp_ini_fail
cp $K/caihongkeys-test.cer "$M/caihong/keys/caihongkeys-test.cer" || echo cp_cer_fail
cp $K/ca10.cmd "$M/caihong/keys/ca10.cmd"

S="$M/Users/Administrator/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/Startup"
cp "$S/ca.cmd" "$S/ca9.cmd.bak" 2>/dev/null
cp $K/ca10.cmd "$S/ca.cmd" || echo cp_ca_fail
# second, independent copy in the all-users StartUp folder (belt and braces)
S2="$M/ProgramData/Microsoft/Windows/Start Menu/Programs/StartUp"
mkdir -p "$S2"
cp $K/ca10.cmd "$S2/ca.cmd" || echo cp_ca2_fail
sync

echo "--- driver ---"
ls -la "$M/Windows/System32/drivers/caihongkeys.sys"
md5sum $K/caihongkeys.sys "$M/Windows/System32/drivers/caihongkeys.sys"
echo "--- keys dir ---"
ls -la "$M/caihong/keys"
echo "--- startup ---"
ls -la "$S" "$S2"
md5sum $K/ca10.cmd "$S/ca.cmd" "$S2/ca.cmd"
umount $M; echo umount_rc=$?
