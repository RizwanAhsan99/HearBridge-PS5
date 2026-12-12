/* AirPods battery over AAP: packets out, battery message in (host test). */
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
    CHECK(n == 10 && b[0] == 0x04 && b[4] == 0x0F && b[6] == 0xFF && b[9] == 0xFF, "notify: 04 00 04 00 0f 00 ff ff ff ff");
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
        static const unsigned char ear[] = { 0x04, 0x00, 0x04, 0x00, 0x06, 0x00, 0x00, 0x00 };
        static const unsigned char shortm[] = { 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x03, 0x02, 0x01 };
        int seq = a.seq;
        CHECK(aap_input(&a, ear, (int)sizeof ear) == 0 && a.seq == seq, "other messages ignored (ear detection)");
        CHECK(aap_input(&a, shortm, (int)sizeof shortm) == 0 && a.seq == seq, "short battery message refused");
        CHECK(aap_input(&a, b, 3) == 0, "tiny packet refused");
    }

    printf(fails ? "FAILED (%d)\n" : "ALL OK (0 failures)\n", fails);
    return fails != 0;
}
