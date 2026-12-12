/* aap.c - AirPods battery and controls over AAP (see aap.h). */
#include "aap.h"

#include <string.h>

#define AAP_OP_BATTERY 0x0004
#define AAP_OP_EAR     0x0006
#define AAP_OP_CONTROL 0x0009
#define AAP_CTL_MODE   0x0D    /* listening mode: 1 off, 2 ANC, 3 transparency, 4 adaptive */
#define AAP_CTL_CA     0x28    /* Conversational Awareness: 1 on, 2 off */
#define AAP_ST_CHARGING     0x01
#define AAP_ST_DISCONNECTED 0x04

void aap_init(aap_state *a)
{
    int i;
    memset(a, 0, sizeof *a);
    for (i = 0; i < AAP_PARTS; i++) { a->lvl[i] = -1; a->chg[i] = -1; }
    a->ca = -1;
    a->ear[0] = a->ear[1] = -1;
}

static int put(unsigned char *out, int max, const unsigned char *p, int n)
{
    if (max < n) return 0;
    memcpy(out, p, (size_t)n);
    return n;
}

int aap_build_handshake(unsigned char *out, int max)
{
    static const unsigned char p[] = { 0x00, 0x00, 0x04, 0x00, 0x01, 0x00, 0x02, 0x00,
                                       0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    return put(out, max, p, (int)sizeof p);
}

int aap_build_features(unsigned char *out, int max)
{
    static const unsigned char p[] = { 0x04, 0x00, 0x04, 0x00, 0x4D, 0x00, 0xD7, 0x00,
                                       0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    return put(out, max, p, (int)sizeof p);
}

int aap_build_notify(unsigned char *out, int max)
{
    static const unsigned char p[] = { 0x04, 0x00, 0x04, 0x00, 0x0F, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    return put(out, max, p, (int)sizeof p);
}

/* Control setting: 04 00 04 00 09 00 <setting> <value> 00 00 00. */
static int control(unsigned char *out, int max, int setting, int value)
{
    unsigned char p[11] = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0, 0, 0x00, 0x00, 0x00 };
    p[6] = (unsigned char)setting;
    p[7] = (unsigned char)value;
    return put(out, max, p, (int)sizeof p);
}

int aap_build_mode(unsigned char *out, int max, int mode)
{
    if (mode < AAP_MODE_OFF || mode > AAP_MODE_ADAPTIVE) return 0;
    return control(out, max, AAP_CTL_MODE, mode);
}

int aap_build_ca(unsigned char *out, int max, int on)
{
    return control(out, max, AAP_CTL_CA, on ? 1 : 2);
}

int aap_input(aap_state *a, const unsigned char *d, int len)
{
    int n, i, op;
    if (len >= 4 && d[0] == 0x01 && d[1] == 0x00 && d[2] == 0x04 && d[3] == 0x00) return AAP_EV_HELLO;
    if (len >= 6 && d[0] == 0x04 && d[1] == 0x00 && d[2] == 0x04 && d[3] == 0x00 && d[4] == 0x2B && d[5] == 0x00)
        return AAP_EV_FEATURES;
    if (len < 7 || d[0] != 0x04 || d[1] != 0x00 || d[2] != 0x04 || d[3] != 0x00) return 0;
    op = d[4] | (d[5] << 8);
    if (op == AAP_OP_CONTROL && len >= 8) {
        if (d[6] == AAP_CTL_MODE && d[7] >= AAP_MODE_OFF && d[7] <= AAP_MODE_ADAPTIVE) {
            a->mode = d[7];
            return AAP_EV_SETTING;
        }
        if (d[6] == AAP_CTL_CA && (d[7] == 1 || d[7] == 2)) {
            a->ca = d[7] == 1;
            return AAP_EV_SETTING;
        }
        return 0;
    }
    /* Ear detection: 04 00 04 00 06 00 <primary> <secondary>. */
    if (op == AAP_OP_EAR && len >= 8) {
        for (i = 0; i < 2; i++) a->ear[i] = d[6 + i] <= AAP_EAR_CASE ? d[6 + i] : -1;
        return AAP_EV_EAR;
    }
    /* Battery: <count> then per part <type> 01 <level> <status> 01. */
    if (op != AAP_OP_BATTERY) return 0;
    n = d[6];
    if (n < 1 || n > 8 || 7 + 5 * n > len) return 0;
    for (i = 0; i < n; i++) {
        const unsigned char *p = d + 7 + 5 * i;
        int k = p[0] == 0x04 ? AAP_LEFT : p[0] == 0x02 ? AAP_RIGHT : p[0] == 0x08 ? AAP_CASE :
                p[0] == 0x01 ? AAP_SINGLE : -1;
        if (k < 0) continue;
        if (p[3] == AAP_ST_DISCONNECTED || p[2] > 100) {
            a->lvl[k] = -1;
            a->chg[k] = -1;
        } else {
            a->lvl[k] = p[2];
            a->chg[k] = p[3] == AAP_ST_CHARGING;
        }
    }
    a->seq++;
    return AAP_EV_BATTERY;
}

int aap_ears_out(const aap_state *a)
{
    if (a->ear[0] == AAP_EAR_IN || a->ear[1] == AAP_EAR_IN) return 0;
    if (a->ear[0] < 0 || a->ear[1] < 0) return -1;
    return 1;
}

int aap_pct(const aap_state *a)
{
    int l = a->lvl[AAP_LEFT], r = a->lvl[AAP_RIGHT];
    if (l >= 0 && r >= 0) return l < r ? l : r;
    if (l >= 0) return l;
    if (r >= 0) return r;
    return a->lvl[AAP_SINGLE];
}

int aap_charging(const aap_state *a)
{
    /* Every bud that reports must be charging: one bud in the case while
     * the other plays is not "charging". */
    int i, any = 0;
    static const int buds[3] = { AAP_LEFT, AAP_RIGHT, AAP_SINGLE };
    for (i = 0; i < 3; i++) {
        if (a->lvl[buds[i]] < 0) continue;
        any = 1;
        if (a->chg[buds[i]] != 1) return 0;
    }
    return any ? 1 : -1;
}
