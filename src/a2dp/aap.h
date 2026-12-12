/* aap.h - AirPods battery and controls over Apple's accessory protocol (AAP).
 *
 * AirPods report no battery over HFP or AVRCP to a non-Apple source; an
 * iPhone or Mac reads it over AAP, on L2CAP PSM 0x1001. We open that
 * channel, send the handshake, ask for notifications and read the battery
 * message (left, right, case: percent + charging), the noise control mode,
 * Conversational Awareness and ear detection; the page can set the first
 * two.
 * Protocol as documented by the LibrePods project. Pure: the caller sends
 * the built packets and feeds every received one to aap_input. */
#ifndef HEARBRIDGE_AAP_H
#define HEARBRIDGE_AAP_H

#define AAP_PSM 0x1001

enum { AAP_LEFT = 0, AAP_RIGHT = 1, AAP_CASE = 2, AAP_SINGLE = 3, AAP_PARTS = 4 };

/* Noise control (listening mode, control setting 0x0D). */
enum { AAP_MODE_OFF = 1, AAP_MODE_ANC = 2, AAP_MODE_TRANSPARENCY = 3, AAP_MODE_ADAPTIVE = 4 };
/* Ear detection per bud. */
enum { AAP_EAR_IN = 0, AAP_EAR_OUT = 1, AAP_EAR_CASE = 2 };
/* What aap_input saw (bits). HELLO / FEATURES: the answers to our
 * handshake and features packets (setup goes on after each). */
enum { AAP_EV_BATTERY = 1, AAP_EV_SETTING = 2, AAP_EV_EAR = 4, AAP_EV_HELLO = 8, AAP_EV_FEATURES = 16 };

typedef struct {
    int lvl[AAP_PARTS];           /* 0..100, -1 unknown or not connected */
    int chg[AAP_PARTS];           /* 1 charging, 0 not, -1 unknown */
    int seq;                      /* bumped on every battery message */
    int mode;                     /* AAP_MODE_*, 0 unknown (no noise control) */
    int ca;                       /* Conversational Awareness: 1 on, 0 off, -1 unknown */
    int ear[2];                   /* AAP_EAR_* for the primary / secondary bud, -1 unknown */
} aap_state;

void aap_init(aap_state *a);
/* Setup, each sent after the answer to the one before (as LibrePods
 * does): handshake, features, notification request. */
int  aap_build_handshake(unsigned char *out, int max);
int  aap_build_features(unsigned char *out, int max);
int  aap_build_notify(unsigned char *out, int max);
/* Set noise control (AAP_MODE_*) / Conversational Awareness (0 / 1). The
 * AirPods answer with the setting in effect, which aap_input reads. */
int  aap_build_mode(unsigned char *out, int max, int mode);
int  aap_build_ca(unsigned char *out, int max, int on);
/* One received packet: AAP_EV_* bits for what it updated, 0 = nothing. */
int  aap_input(aap_state *a, const unsigned char *d, int len);
/* 1 = both buds out of the ears (or in the case), 0 = one is in an ear,
 * -1 unknown. */
int  aap_ears_out(const aap_state *a);
/* The headset's level for the page: the lower bud (case left out), else
 * a single-battery device (AirPods Max), -1 unknown. */
int  aap_pct(const aap_state *a);
/* 1 = every reporting bud (or the single battery) is charging, 0 not,
 * -1 unknown. */
int  aap_charging(const aap_state *a);

#endif
