#!/system/bin/sh
# puttouch.sh - run on Android: installs a freshly built caihongtouch package into
# C:\caihongtouch\ and swaps the logon script to ca11.cmd (keys + touch + shutdown).
# Expects files under /data/local/tmp/touch/.
M=/data/local/tmp/mnt_winrw
umount /data/local/tmp/mnt_winro 2>/dev/null
umount $M 2>/dev/null
ntfsfix -d /dev/block/sda17 2>&1 | tail -1
mkdir -p $M
ntfs-3g -o big_writes /dev/block/sda17 $M || { echo MOUNT_FAIL; exit 1; }
K=/data/local/tmp/touch
mkdir -p "$M/caihongtouch"
cp $K/caihongtouch.sys "$M/caihongtouch/caihongtouch.sys" || echo cp_sys_fail
cp $K/caihongtouch.inf "$M/caihongtouch/caihongtouch.inf" || echo cp_inf_fail
cp $K/caihongtouch.cat "$M/caihongtouch/caihongtouch.cat" || echo cp_cat_fail
cp $K/caihongtouch-test.cer "$M/caihongtouch/caihongtouch-test.cer" || echo cp_cer_fail
S1="$M/Users/Administrator/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/Startup"
S2="$M/ProgramData/Microsoft/Windows/Start Menu/Programs/StartUp"
cp $K/ca11.cmd "$S1/ca.cmd"
cp $K/ca11.cmd "$S2/ca.cmd"
cp $K/ca11.cmd "$M/caihong/keys/ca11.cmd"
cp $K/ca11.cmd "$M/caihongtouch/ca11.cmd"
sync
echo "--- touch pkg ---"
ls -la "$M/caihongtouch"
md5sum $K/caihongtouch.sys "$M/caihongtouch/caihongtouch.sys"
echo "--- startup ---"
md5sum $K/ca11.cmd "$S1/ca.cmd" "$S2/ca.cmd"
umount $M; echo umount_rc=$?
