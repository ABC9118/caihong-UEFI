#!/usr/bin/env python3
"""Generate caihong-winimg Release notes (markdown) from build artifacts.

Consumes the reports artifact (build-manifest.json + partition-layout.json)
and the segments artifact (manifest.json) — the exact files release-
windows-package.yml downloads via gh run download.

Usage:
    python3 release_notes.py --build-manifest build-manifest.json \
        --layout partition-layout.json --segments-manifest manifest.json \
        --tag winimg-20261224-75b21e1 --out notes.md

Units: GB = 2^30 B (与 Windows 资源管理器一致)。
"""
import argparse
import json
import sys


def gb(n: int) -> str:
    return f"{n / 2**30:.2f} GB"


def trim_table(trim: dict) -> list:
    lines = ["| 选项 | 状态 | 明细 |", "|---|---|---|"]
    mark = {"applied": "applied", "failed": "failed", "skipped": "skipped",
            "skipped-warn": "skipped-warn", "recorded": "recorded"}
    for oid, o in trim.get("options", {}).items():
        st = o.get("status", "?")
        detail = str(o.get("detail", ""))[:100]
        lines.append(f"| {oid} | {mark.get(st, st)} | {detail} |")
    unk = trim.get("unknown_options") or []
    if unk:
        lines.append("")
        lines.append(f"未识别选项（已跳过+警告）：{', '.join(unk)}")
    return lines


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-manifest", required=True)
    ap.add_argument("--layout", required=True)
    ap.add_argument("--segments-manifest", required=True)
    ap.add_argument("--tag", default="")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()

    with open(a.build_manifest, encoding="utf-8-sig") as f:
        b = json.load(f)
    with open(a.layout, encoding="utf-8-sig") as f:
        lay = json.load(f)
    with open(a.segments_manifest, encoding="utf-8-sig") as f:
        seg = json.load(f)

    tag = a.tag or b.get("image_version", "?")
    iso = b.get("iso", {})
    drivers = b.get("drivers", {})
    trim = b.get("trim", {})
    bake = b.get("bake", {})
    sparse = b.get("sparse_stats", {}) or {}
    L = []
    L.append(f"# caihong Windows 镜像 {tag}（v2 刻录模型）")
    L.append("")
    L.append(f"- 构建日期：{b.get('build_date_utc','?')} UTC / {b.get('build_date_cst','?')}")
    L.append(f"- git sha：`{b.get('git_sha','?')}`（CI run {b.get('workflow_run','?')}）")
    L.append(f"- 镜像卷：{gb(int(b.get('volume_bytes', 0)))}（4Kn NTFS 裸卷，偏移 0 = 引导扇区）")
    L.append("")
    L.append("## 分区说明（构建时规定，刷机端不可自定义）")
    L.append("")
    L.append(f"- 型号锁：{lay.get('model','?')}（仅此型号）")
    L.append(f"- 分配给 Windows 总空间：**{lay.get('total_gb','?')} GB** = ESP {lay.get('esp_gb','?')} GB"
             f" + windows 分区 {lay.get('windows_gb','?')} GB（1 GB = 2^30 B，整数 GB）")
    L.append(f"- esp：{lay.get('esp_bytes','?')} B（type GUID {lay.get('esp_type_guid','?')}）")
    L.append(f"- windows：{lay.get('windows_bytes','?')} B（type GUID {lay.get('windows_type_guid','?')}）")
    L.append(f"- 刻录来源：{lay.get('carve_source','?')}（收缩）；userdata 基线 {gb(int(lay.get('userdata_baseline_bytes', 0)))}")
    L.append(f"- 对齐：{lay.get('alignment','?')}")
    L.append("- 旧 sda17(windows)/sda15(esp) 保留并 rename 为 windows-legacy/esp-legacy（by-name 消歧），验证门过后可手动 --remove 回收")
    L.append("")
    L.append("## ISO 与精简细节")
    L.append("")
    L.append(f"- ISO：{iso.get('size',0)/2**30:.2f} GB，sha256 `{str(iso.get('sha256','?'))[:16]}…`，ImageIndex {iso.get('image_index','?')}")
    L.append(f"- skip_oobe：{b.get('skip_oobe')}（unattend：spec.cmd Administrator 激活 + AutoLogon 直进桌面）")
    L.append("")
    L.append("### 精简项（failed = 警告不停构建）")
    L.append("")
    L.extend(trim_table(trim))
    L.append("")
    L.append(f"### 驱动注入：{drivers.get('status','?')}")
    L.append("")
    if drivers.get("status") == "ok":
        L.append("- caihongkeys：文件级灌入 + 首启 sc/certutil 激活（#68 部署模式）")
    else:
        L.append("- caihongkeys 未注入（警告级，不影响产出；首启无驱动激活环节）")
    L.append("")
    L.append("### bake 层逐项")
    L.append("")
    for it in bake.get("items", []):
        L.append(f"- {it.get('item','?')}：{it.get('status','?')} — {str(it.get('detail',''))[:100]}")
    L.append("")
    L.append("## 分段镜像（sparse v1 + 独立 zstd 帧）")
    L.append("")
    L.append(f"- 段数：{seg.get('segment_count','?')}；合并后虚拟尺寸 {gb(int(seg.get('source_bytes', 0)))}")
    L.append(f"- 压缩合计：{gb(int(seg.get('total_compressed_bytes', 0)))}；source_sha256 `{str(seg.get('source_sha256','?'))[:16]}…`")
    L.append(f"- sparse 真实数据：{gb(int(sparse.get('data_bytes', 0)))}（其余为 don't-care 孔）")
    L.append("")
    L.append("## 刷入（两个自包含套件，解压即用）")
    L.append("")
    L.append("- **winflash.zip**（PC 编排，fastboot 写入）：flash-windows.ps1 合并分段（merge.ps1+zstd.exe）")
    L.append("  → 预检/型号锁/预算 → GPT 备份存证 → recovery 内 GPT 修补 → userdata 重格式")
    L.append("  → 新 ESP 格式化+旧 ESP 播种 → `fastboot flash windows` → 复核")
    L.append("- **androidflash.zip**（设备 root，两阶段）：阶段一（GPT 修补+userdata 重格式，")
    L.append("  逐个询问尺寸，推荐 userdata 保留 300 GB）→ 开机复制镜像 → 阶段二")
    L.append("  （ESP 格式化+播种 → sparseflash 流式写入 windows，进度%+速度+ETA → ntfsfix → 复核）")
    L.append("- 合并分卷到文件：sparseflash --output-file（安卓脚本 MERGE_TO_FILE=1；PC 侧 merge.ps1）")
    L.append("")
    L.append("## 首启验证门（逐项过）")
    L.append("")
    L.append("- [ ] 固件日志 KEP semester 行（26300 winload）")
    L.append("- [ ] autologon Administrator 直达桌面（无 OOBE）")
    L.append("- [ ] C:\\caihong\\keys\\bake.log（certutil/sc/compact/NetFx3 逐项状态）")
    L.append("- [ ] ESP CaiHongLoop recon 日志")
    L.append("- [ ] chkdsk 卷卫生")
    L.append("- [ ] 触摸 T0' 探针：构建期离线预绑定（Services\\caihongtouch + Enum\\ACPI\\NVT36532\\0 Driver 直引）→ PnP 会话 0 枚举期绑定即触发 DriverEntry 探针——卷面 C:\\Windows\\caihongtouch.log 出现 bb t1..t10/chipid（**无需等到桌面/会话 1**，首启黑屏卷回收 log 即判）；bake.log touch_pnputil_rc=0 为死点修复后 DriverStore 规范化确认")
    L.append("")
    L.append("## 回滚")
    L.append("")
    L.append("- GPT 回滚：`gptwrite --restore <disk> <head.bin> <tail.bin> --force`（刷机前脚本强制备份头尾各 10MiB，PC 端存证）")
    L.append("- **userdata 数据不可回滚**：刻录前置条件 = userdata 重格式（f2fs 不可缩），/data 原有数据全部销毁")
    L.append("- 变砖防护：SanPolicy=4 已烘入镜像（partmgr 磁盘离线守卫）；EDL/9008 救砖手段请先就位")
    L.append("")
    L.append("## 已知边界（v2 继承 v1）")
    L.append("")
    L.append("- 仅适配 512GB 型号（型号锁：userdata/esp/windows 三项尺寸基线比对）")
    L.append("- 不支持 install.esd；UpdatePackages（MSU）v1 不支持")
    L.append("- CBS 孤儿清单为已知边界（验证门覆盖）；消费版 Edge/OneDrive 文件级删除按 tiny11builder 同表")
    L.append("- 过渡启动：旧 Windows（windows-legacy）仍可引导；BCD 重定向走 esp-bootstrap（指向新 windows 分区偏移）")
    L.append("")
    L.append("源构建 run 产物经 `gh run download` 取得；本 Release 由 release-windows-package 手动 dispatch 生成。")

    text = "\n".join(L) + "\n"
    with open(a.out, "w", encoding="utf-8") as f:
        f.write(text)
    print(f"notes -> {a.out} ({len(L)} lines)")


if __name__ == "__main__":
    sys.exit(main())
