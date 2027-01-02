/* User-mode control tool for TB710ADSP v1.0.0.4 staged driver. Pure ASCII output. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define IOCTL_ADSP_GET_STATUS 0x222400u
#define IOCTL_ADSP_RUN_STAGE  0x222404u

typedef struct {
    uint32_t magic, done_mask;
    uint32_t smem_toc_ok, item429_found, item443_found, slave_kernel_val;
    uint32_t item478_found, item479_found, item480_found, item480_size;
    uint32_t qmp_magic, qmp_ver, qmp_mcore_link, qmp_mcore_link_ack, qmp_mcore_ch, qmp_mcore_ch_ack;
    uint32_t qmp_ucore_ch, qmp_ucore_ch_ack, qmp_box_used;
    uint32_t meta_dtb_loaded, meta_adsp_loaded, crash_found;
} ADSP_STATUS_OUT;

typedef struct {
    int32_t stage, rc;
    uint32_t done_mask, x0_lo, x0_hi, x1_lo, x1_hi, ex0, ex1, ex2, ex3;
} ADSP_STAGE_OUT;

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("usage: adsp_ctl.exe status | run <0..25> [arg] | pos\n");
        return 1;
    }
    HANDLE h = CreateFileW(L"\\\\.\\Tb710AdspPil", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        printf("OPEN_FAIL err=%lu\n", (unsigned long)GetLastError());
        return 2;
    }

    if (strcmp(argv[1], "status") == 0) {
        ADSP_STATUS_OUT s;
        memset(&s, 0, sizeof(s));
        DWORD got = 0;
        BOOL ok = DeviceIoControl(h, IOCTL_ADSP_GET_STATUS, NULL, 0, &s, sizeof(s), &got, NULL);
        if (!ok || got < sizeof(s)) {
            printf("IOCTL_FAIL err=%lu got=%lu\n", (unsigned long)GetLastError(), (unsigned long)got);
            CloseHandle(h);
            return 3;
        }
        printf("STATUS magic=0x%08lX dm=0x%08lX toc=%lu i429=%lu i443=%lu sv=0x%08lX i478=%lu i479=%lu i480=%lu f480sz=0x%lX crash=%lu "
               "qmp(magic=0x%08lX ver=%lu ml=0x%lX mla=0x%lX mc=0x%lX mca=0x%lX uc=0x%lX uca=0x%lX box=%lu) meta=%lu,%lu\n",
               (unsigned long)s.magic, (unsigned long)s.done_mask, (unsigned long)s.smem_toc_ok, (unsigned long)s.item429_found,
               (unsigned long)s.item443_found, (unsigned long)s.slave_kernel_val, (unsigned long)s.item478_found,
               (unsigned long)s.item479_found, (unsigned long)s.item480_found, (unsigned long)s.item480_size,
               (unsigned long)s.crash_found, (unsigned long)s.qmp_magic, (unsigned long)s.qmp_ver,
               (unsigned long)s.qmp_mcore_link, (unsigned long)s.qmp_mcore_link_ack, (unsigned long)s.qmp_mcore_ch,
               (unsigned long)s.qmp_mcore_ch_ack, (unsigned long)s.qmp_ucore_ch, (unsigned long)s.qmp_ucore_ch_ack,
               (unsigned long)s.qmp_box_used, (unsigned long)s.meta_dtb_loaded, (unsigned long)s.meta_adsp_loaded);
        CloseHandle(h);
        return (s.magic == 0x54424453u) ? 0 : 4;
    }

    if (strcmp(argv[1], "pos") == 0) {
        uint32_t o[4] = { 0, 0, 0, 0 };
        DWORD got = 0;
        BOOL ok = DeviceIoControl(h, 0x222418u, NULL, 0, o, sizeof(o), &got, NULL);
        if (!ok || got < sizeof(o)) {
            printf("POS_FAIL err=%lu got=%lu\n", (unsigned long)GetLastError(), (unsigned long)got);
            CloseHandle(h);
            return 7;
        }
        printf("POS play=0x%08lX%08lX idx=%lu state=%lu\n",
               (unsigned long)o[1], (unsigned long)o[0], (unsigned long)o[2], (unsigned long)o[3]);
        CloseHandle(h);
        return 0;
    }

    if (strcmp(argv[1], "run") == 0 && argc >= 3) {
        uint32_t st = (uint32_t)strtoul(argv[2], NULL, 10);
        if (st > 25) { CloseHandle(h); return 5; }
        uint32_t in2[2];
        in2[0] = st;
        in2[1] = (argc >= 4) ? (uint32_t)strtoul(argv[3], NULL, 0) : 0u;
        ADSP_STAGE_OUT o;
        memset(&o, 0, sizeof(o));
        DWORD got = 0;
        BOOL ok = DeviceIoControl(h, IOCTL_ADSP_RUN_STAGE, in2, sizeof(in2), &o, sizeof(o), &got, NULL);
        if (!ok || got < sizeof(o)) {
            printf("STAGE %lu IOCTL_FAIL err=%lu got=%lu\n", (unsigned long)st, (unsigned long)GetLastError(), (unsigned long)got);
            CloseHandle(h);
            return 6;
        }
        printf("STAGE %ld rc=%ld (0x%08lX) dm=0x%08lX x0=0x%lX%08lX x1=0x%lX%08lX ex0=0x%08lX ex1=0x%08lX ex2=0x%08lX ex3=0x%08lX\n",
               (long)o.stage, (long)o.rc, (unsigned long)o.rc, (unsigned long)o.done_mask,
               (unsigned long)o.x0_hi, (unsigned long)o.x0_lo, (unsigned long)o.x1_hi, (unsigned long)o.x1_lo,
               (unsigned long)o.ex0, (unsigned long)o.ex1, (unsigned long)o.ex2, (unsigned long)o.ex3);
        CloseHandle(h);
        return o.rc == 0 ? 0 : 10;
    }

    printf("unknown command\n");
    CloseHandle(h);
    return 1;
}
