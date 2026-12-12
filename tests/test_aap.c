/* AirPods over AAP: battery, noise control, Conversational Awareness, ear detection (host test). */
#include "aap.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, m) do { if (c) printf("ok   %s\n", m); else { printf("FAIL %s\n", m); fails++; } } while (0)

int main(void)
{
    aap_state a;
    unsigned char b[32];
    int n;

    aap_init(&a);
    CHECK(aap_pct(&a) == -1 && aap_charging(&a) == -1, "init: nothing known");
    n = aap_build_handshake(b, sizeof b);
    CHECK(n == 16 && b[0] == 0x00 && b[2] == 0x04 && b[4] == 0x01 && b[6] == 0x02, "handshake: 16 bytes, 00 00 04 00 01 00 02 00 ...");
    n = aap_build_notify(b, sizeof b);
    CHECK(n == 11 && b[0] == 0x04 && b[4] == 0x0F && b[6] == 0xFF && b[10] == 0xFF, "notify: 04 00 04 00 0f 00 ff ff ff ff ff");
    n = aap_build_features(b, sizeof b);
    CHECK(n == 14 && b[4] == 0x4D && b[6] == 0xD7 && b[13] == 0, "features: 04 00 04 00 4d 00 d7 00 ...");
    {
        static const unsigned char hello[] = { 0x01, 0x00, 0x04, 0x00, 0x00, 0x00, 0x01, 0x00 };
        static const unsigned char feat[] = { 0x04, 0x00, 0x04, 0x00, 0x2b, 0x00, 0x01, 0x54 };
        CHECK(aap_input(&a, hello, (int)sizeof hello) == AAP_EV_HELLO, "setup: handshake answer seen");
        CHECK(aap_input(&a, feat, (int)sizeof feat) == AAP_EV_FEATURES, "setup: features answer seen");
    }
    CHECK(aap_build_handshake(b, 8) == 0, "no room: nothing built");

    {
        /* Right 100 % not charging, left 99 % not charging, case 17 % charging. */
        static const unsigned char m[] = { 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x03,
                                           0x02, 0x01, 0x64, 0x02, 0x01,
                                           0x04, 0x01, 0x63, 0x02, 0x01,
                                           0x08, 0x01, 0x11, 0x01, 0x01 };
        CHECK(aap_input(&a, m, (int)sizeof m) == 1, "battery: message taken");
        CHECK(a.lvl[AAP_LEFT] == 99 && a.lvl[AAP_RIGHT] == 100 && a.lvl[AAP_CASE] == 17,
              "battery: left 99, right 100, case 17");
        CHECK(a.chg[AAP_CASE] == 1 && a.chg[AAP_LEFT] == 0, "battery: case charging, buds not");
        CHECK(aap_pct(&a) == 99 && aap_charging(&a) == 0, "battery: page shows the lower bud, not charging");
    }
    {
        /* Left bud back in the case (charging), right playing: not "charging". */
        static const unsigned char m[] = { 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x02,
                                           0x04, 0x01, 0x50, 0x01, 0x01,
                                           0x02, 0x01, 0x46, 0x02, 0x01 };
        aap_input(&a, m, (int)sizeof m);
        CHECK(aap_pct(&a) == 70 && aap_charging(&a) == 0, "battery: one bud charging is not charging");
    }
    {
        /* Right bud gone (status 4): the left one alone. */
        static const unsigned char m[] = { 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x02,
                                           0x02, 0x01, 0x00, 0x04, 0x01,
                                           0x04, 0x01, 0x2d, 0x01, 0x01 };
        aap_input(&a, m, (int)sizeof m);
        CHECK(a.lvl[AAP_RIGHT] == -1 && aap_pct(&a) == 45 && aap_charging(&a) == 1,
              "battery: disconnected bud dropped, the other charging");
    }
    {
        /* AirPods Max: one battery. */
        static const unsigned char m[] = { 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x01,
                                           0x01, 0x01, 0x3c, 0x02, 0x01 };
        aap_state s;
        aap_init(&s);
        aap_input(&s, m, (int)sizeof m);
        CHECK(aap_pct(&s) == 60 && aap_charging(&s) == 0, "battery: single battery (AirPods Max)");
    }
    {
        static const unsigned char ear[] = { 0x04, 0x00, 0x04, 0x00, 0x1d, 0x00, 0x00, 0x00 };
        static const unsigned char shortm[] = { 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x03, 0x02, 0x01 };
        int seq = a.seq;
        CHECK(aap_input(&a, ear, (int)sizeof ear) == 0 && a.seq == seq, "other messages ignored (device info)");
        CHECK(aap_input(&a, shortm, (int)sizeof shortm) == 0 && a.seq == seq, "short battery message refused");
        CHECK(aap_input(&a, b, 3) == 0, "tiny packet refused");
    }

    {
        /* Noise control / Conversational Awareness: what the AirPods report,
         * and the packets we send to change them. */
        static const unsigned char trans[] = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x0d, 0x03, 0x00, 0x00, 0x00 };
        static const unsigned char caoff[] = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x28, 0x02, 0x00, 0x00, 0x00 };
        static const unsigned char other[] = { 0x04, 0x00, 0x04, 0x00, 0x09, 0x00, 0x1f, 0x50, 0x50, 0x00, 0x00 };
        aap_state s;
        aap_init(&s);
        CHECK(s.mode == 0 && s.ca == -1 && s.ear[0] == -1, "controls: unknown at first");
        CHECK(aap_input(&s, trans, (int)sizeof trans) == AAP_EV_SETTING && s.mode == AAP_MODE_TRANSPARENCY,
              "controls: 0d 03 -> transparency");
        CHECK(aap_input(&s, caoff, (int)sizeof caoff) == AAP_EV_SETTING && s.ca == 0, "controls: 28 02 -> conversational awareness off");
        CHECK(aap_input(&s, other, (int)sizeof other) == 0 && s.mode == AAP_MODE_TRANSPARENCY, "controls: other settings ignored");
        n = aap_build_mode(b, sizeof b, AAP_MODE_ANC);
        CHECK(n == 11 && b[4] == 0x09 && b[6] == 0x0d && b[7] == 0x02 && b[8] == 0, "controls: set noise cancellation 09 00 0d 02");
        CHECK(aap_build_mode(b, sizeof b, 5) == 0 && aap_build_mode(b, sizeof b, 0) == 0, "controls: bad mode refused");
        n = aap_build_ca(b, sizeof b, 1);
        CHECK(n == 11 && b[6] == 0x28 && b[7] == 0x01, "controls: conversational awareness on 28 01");
        n = aap_build_ca(b, sizeof b, 0);
        CHECK(b[7] == 0x02, "controls: conversational awareness off 28 02");

        /* Ear detection: 04 00 04 00 06 00 <primary> <secondary>. */
        {
            unsigned char ear[8] = { 0x04, 0x00, 0x04, 0x00, 0x06, 0x00, 0x00, 0x00 };
            CHECK(aap_ears_out(&s) == -1, "ears: unknown at first");
            CHECK(aap_input(&s, ear, 8) == AAP_EV_EAR && aap_ears_out(&s) == 0, "ears: both in");
            ear[6] = 0x01;
            aap_input(&s, ear, 8);
            CHECK(aap_ears_out(&s) == 0, "ears: one out, one in -> not out");
            ear[7] = 0x01;
            aap_input(&s, ear, 8);
            CHECK(aap_ears_out(&s) == 1, "ears: both out");
            ear[6] = 0x02;
            aap_input(&s, ear, 8);
            CHECK(aap_ears_out(&s) == 1 && s.ear[0] == AAP_EAR_CASE, "ears: one in the case, one out -> out");
        }
    }

    printf(fails ? "FAILED (%d)\n" : "ALL OK (0 failures)\n", fails);
    return fails != 0;
}
