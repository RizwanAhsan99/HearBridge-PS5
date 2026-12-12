/* aap.h - AirPods battery over Apple's accessory protocol (AAP).
 *
 * AirPods report no battery over HFP or AVRCP to a non-Apple source; an
 * iPhone or Mac reads it over AAP, on L2CAP PSM 0x1001. We open that
 * channel, send the handshake, ask for notifications and read the battery
 * message (left, right, case: percent + charging). Nothing else is used.
 * Protocol as documented by the LibrePods project. Pure: the caller sends
 * the built packets and feeds every received one to aap_input. */
#ifndef HEARBRIDGE_AAP_H
#define HEARBRIDGE_AAP_H

#define AAP_PSM 0x1001

enum { AAP_LEFT = 0, AAP_RIGHT = 1, AAP_CASE = 2, AAP_SINGLE = 3, AAP_PARTS = 4 };

typedef struct {
    int lvl[AAP_PARTS];           /* 0..100, -1 unknown or not connected */
    int chg[AAP_PARTS];           /* 1 charging, 0 not, -1 unknown */
    int seq;                      /* bumped on every battery message */
} aap_state;

void aap_init(aap_state *a);
/* Packets we send: the handshake first, then the notification request. */
int  aap_build_handshake(unsigned char *out, int max);
int  aap_build_notify(unsigned char *out, int max);
/* One received packet. 1 = it was a battery message (state updated). */
int  aap_input(aap_state *a, const unsigned char *d, int len);
/* The headset's level for the page: the lower bud (case left out), else
 * a single-battery device (AirPods Max), -1 unknown. */
int  aap_pct(const aap_state *a);
/* 1 = every reporting bud (or the single battery) is charging, 0 not,
 * -1 unknown. */
int  aap_charging(const aap_state *a);

#endif
