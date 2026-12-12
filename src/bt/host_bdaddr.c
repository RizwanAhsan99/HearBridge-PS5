/* host_bdaddr.c - see host_bdaddr.h. */
#include "host_bdaddr.h"

#include <stdio.h>
#include <string.h>

#include "hci_cmd.h"
#include "log.h"
#include "realtek_fw.h"

/* ---- file -------------------------------------------------------------- */

static char g_dir_override[128];
static char g_path_buf[2][160];

void hb_host_bdaddr_dir_override(const char *dir)
{
    snprintf(g_dir_override, sizeof g_dir_override, "%s", dir ? dir : "");
}

static const char *in_dir(int which, const char *def, const char *name)
{
    if (!g_dir_override[0]) return def;
    snprintf(g_path_buf[which], sizeof g_path_buf[which], "%s/%s", g_dir_override, name);
    return g_path_buf[which];
}

static const char *host_path(void)
{
    return in_dir(0, HB_HOST_BDADDR_PATH, "host_bdaddr");
}

static const char *console_path(void)
{
    return in_dir(1, HB_CONSOLE_BDADDR_PATH, "console_bdaddr");
}

static int parse_addr_line(const char *line, unsigned char out[6])
{
    unsigned b[6];
    int n, i;

    if (!line || !out) return 0;
    n = sscanf(line, "%02x:%02x:%02x:%02x:%02x:%02x",
               &b[5], &b[4], &b[3], &b[2], &b[1], &b[0]);
    if (n != 6) return 0;
    for (i = 0; i < 6; i++) {
        if (b[i] > 0xff) return 0;
        out[i] = (unsigned char)b[i];
    }
    return 1;
}

/* Address on the first line; *usb = 1 when the second line says "usb". */
static int read_addr_file(const char *path, unsigned char out[6], int *usb)
{
    FILE *f;
    char line[64], tag[16] = "";

    f = fopen(path, "r");
    if (!f) return 0;
    if (!fgets(line, sizeof line, f)) {
        fclose(f);
        return 0;
    }
    if (!fgets(tag, sizeof tag, f)) tag[0] = 0;
    fclose(f);
    line[strcspn(line, "\r\n")] = 0;
    tag[strcspn(tag, "\r\n")] = 0;
    if (usb) *usb = !strcmp(tag, "usb");
    return parse_addr_line(line, out);
}

static int write_addr_file(const char *path, const unsigned char addr[6], const char *tag)
{
    FILE *f;
    char astr[18];

    hci_addr_str(addr, astr);
    f = fopen(path, "w");
    if (!f) {
        log_line("host_bdaddr: cannot write %s", path);
        return 0;
    }
    fprintf(f, "%s\n%s", astr, tag ? tag : "");
    if (tag) fputc('\n', f);
    fclose(f);
    return 1;
}

static int same_addr(const unsigned char a[6], const unsigned char b[6]);

/* 1.4.4 and older saved the console's address as the shared one (no "usb"
 * line). Keep that address as the console's and retire the file. */
static void retire_old_file(void)
{
    unsigned char old[6], con[6];
    char astr[18];
    int usb = 0;

    if (!read_addr_file(host_path(), old, &usb) || usb) return;
    hci_addr_str(old, astr);
    if (!read_addr_file(console_path(), con, NULL))
        (void)write_addr_file(console_path(), old, NULL);
    remove(host_path());
    log_line("host_bdaddr: old shared %s may be the console's address: never put on a USB stick "
             "again (pair headsets on the stick once more)", astr);
}

int hb_host_bdaddr_console_load(unsigned char out[6])
{
    if (!out) return 0;
    retire_old_file();
    return read_addr_file(console_path(), out, NULL);
}

int hb_host_bdaddr_load(unsigned char out[6])
{
    unsigned char con[6];
    int usb = 0;

    if (!out) return 0;
    retire_old_file();
    if (!read_addr_file(host_path(), out, &usb) || !usb) return 0;
    if (read_addr_file(console_path(), con, NULL) && same_addr(con, out)) return 0;
    return 1;
}

int hb_host_bdaddr_save(const unsigned char addr[6])
{
    char astr[18];

    if (!addr || !write_addr_file(host_path(), addr, "usb")) return 0;
    hci_addr_str(addr, astr);
    log_line("host_bdaddr: saved %s", astr);
    return 1;
}

static int read_bd_addr(hci_t hci, unsigned char out[6])
{
    unsigned char cc[32];
    int cc_len = 0;

    if (!hci_cmd_sync(hci, HB_OP_READ_BD_ADDR, NULL, 0, cc, &cc_len, (int)sizeof cc)
        || cc_len < 12 || cc[5] != 0)
        return 0;
    memcpy(out, cc + 6, 6);
    return 1;
}

static int same_addr(const unsigned char a[6], const unsigned char b[6])
{
    return memcmp(a, b, 6) == 0;
}

/* ---- CSR: BCCMD PSKEY_BDADDR + warm reset (BlueZ tools/bdaddr.c) -------- */

#define HB_OP_CSR_BCCMD 0xfc00

static int csr_vendor(hci_t hci, const unsigned char *body, int body_len,
                      unsigned char *rp, int *rp_len, int rp_max)
{
    unsigned char cp[64];
    int n;

    if (body_len < 0 || body_len > 60) return 0;
    cp[0] = 0xc2;
    memcpy(cp + 1, body, (size_t)body_len);
    n = 0;
    if (!hci_cmd_vendor(hci, HB_OP_CSR_BCCMD, cp, body_len + 1, rp, &n, rp_max))
        return 0;
    if (rp_len) *rp_len = n;
    if (n == 0)
        return 1; /* Command Complete only — verify after warm reset */
    if (rp[0] != 0xc2) {
        log_line("host_bdaddr: CSR BCCMD reply missing 0xc2 (n=%d first=%02x%02x%02x)",
                 n, n > 0 ? rp[0] : 0, n > 1 ? rp[1] : 0, n > 2 ? rp[2] : 0);
        return 0;
    }
    return 1;
}

static int csr_write_bdaddr(hci_t hci, const unsigned char addr[6])
{
    /* BlueZ csr_write_bd_addr: PSKEY_BDADDR layout with zero pads. */
    unsigned char cmd[] = {
        0x02, 0x00, 0x0c, 0x00, 0x11, 0x47, 0x03, 0x70,
        0x00, 0x00, 0x01, 0x00, 0x04, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    unsigned char rp[64];
    int rp_len = 0;

    cmd[16] = addr[2];
    cmd[17] = 0x00;
    cmd[18] = addr[0];
    cmd[19] = addr[1];
    cmd[20] = addr[3];
    cmd[21] = 0x00;
    cmd[22] = addr[4];
    cmd[23] = addr[5];

    if (!csr_vendor(hci, cmd, (int)sizeof cmd, rp, &rp_len, (int)sizeof rp))
        return 0;
    /* Status words at offsets 9..10 of the vendor payload (after 0xc2). */
    if (rp_len >= 11 && (rp[9] | (rp[10] << 8)) != 0) {
        log_line("host_bdaddr: CSR PSKEY_BDADDR status %#04x",
                 (unsigned)(rp[9] | (rp[10] << 8)));
        return 0;
    }
    return 1;
}

/* BCCMD warm reset (VARID 0x4001) drops the CSR8510 USB HCI pipe on PS5
 * (Input/output error on the next command) and left bring-up dead. Persist
 * PSKEY_BDADDR only; the new address loads on the next USB re-enumeration
 * (unplug/replug or a later reopen). Soft HCI Reset does not reload PS. */
static int csr_apply(hci_t hci, const unsigned char want[6])
{
    char astr[18];

    hci_addr_str(want, astr);
    if (!csr_write_bdaddr(hci, want)) {
        log_line("host_bdaddr: CSR write %s failed", astr);
        return 0;
    }
    log_line("host_bdaddr: CSR PSKEY_BDADDR saved as %s "
             "(no warm reset — unplug/replug this stick once to apply)",
             astr);
    return 1;
}

/* ---- public ------------------------------------------------------------ */

int hb_bdaddr_usb_pick(const unsigned char *shared, const unsigned char *console,
                       const unsigned char cur[6], unsigned char out[6])
{
    if (shared && !(console && same_addr(shared, console))) {
        memcpy(out, shared, 6);
        return 0;
    }
    memcpy(out, cur, 6);
    /* A stick that still carries the console's address (a CSR keeps it, a
     * patched Realtek until it loses power): move it to a nearby one. */
    if (console && same_addr(cur, console)) out[2] ^= 0x80;
    return 1;
}

void hb_host_bdaddr_learn_console(hci_t hci)
{
    unsigned char cur[6], saved[6];
    char astr[18];

    if (!read_bd_addr(hci, cur)) {
        log_line("host_bdaddr: console READ_BD_ADDR failed");
        return;
    }
    hci_addr_str(cur, astr);
    if (hb_host_bdaddr_console_load(saved) && same_addr(saved, cur)) {
        log_line("host_bdaddr: console %s (already known)", astr);
        return;
    }
    if (write_addr_file(console_path(), cur, NULL))
        log_line("host_bdaddr: console %s kept for the console only (never put on a USB stick)", astr);
}

int hb_host_bdaddr_sync_usb(hci_t hci, int is_csr, int is_realtek)
{
    unsigned char shared[6], con[6], cur[6], want[6];
    char wastr[18], castr[18];
    int have_shared, have_con, wrote = 0;

    have_shared = hb_host_bdaddr_load(shared);
    have_con = hb_host_bdaddr_console_load(con);
    if (!read_bd_addr(hci, cur)) {
        log_line("host_bdaddr: READ_BD_ADDR failed before sync");
        return 1;
    }
    hci_addr_str(cur, castr);

    if (hb_bdaddr_usb_pick(have_shared ? shared : NULL, have_con ? con : NULL, cur, want)) {
        hci_addr_str(want, wastr);
        hb_host_bdaddr_save(want);
        log_line("host_bdaddr: USB %s remembered as shared host address", wastr);
    }

    hci_addr_str(want, wastr);
    if (same_addr(cur, want)) {
        log_line("host_bdaddr: USB already %s (matches shared)", castr);
        return 1;
    }

    log_line("host_bdaddr: USB is %s, %s %s", castr,
             have_con && same_addr(cur, con) ? "the console's address, moving it to" : "cloning shared",
             wastr);

    if (is_csr) {
        wrote = csr_apply(hci, want);
    } else if (is_realtek) {
        /* 0xFC61 is Read_REG16 on Realtek — not a BD_ADDR write. Address is
         * set via vendor config offset 0x0030 appended to the 0xFC20 patch. */
        hb_rtl_bdaddr_override(want);
        wrote = hb_rtl_repatch_bdaddr(hci, want);
        hb_rtl_bdaddr_override(NULL);
    } else {
        log_line("host_bdaddr: no write path for this chip (leaving %s)", castr);
        return 1;
    }

    if (!read_bd_addr(hci, cur)) {
        log_line("host_bdaddr: READ_BD_ADDR failed after write");
        return 1;
    }
    hci_addr_str(cur, castr);
    if (same_addr(cur, want))
        log_line("host_bdaddr: verified USB BD_ADDR %s", castr);
    else
        log_line("host_bdaddr: after write USB still %s (wanted %s)%s",
                 castr, wastr, wrote ? "" : " — write failed");
    return 1;
}
