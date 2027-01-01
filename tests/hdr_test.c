/* HDR's maths (port/hdr.h). hdr_test */
#include <math.h>
#include <stdio.h>

#include "port/hdr.h"

static int failed;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

static int near(float a, float b, float by) {
    return fabsf(a - b) <= by;
}

int main(void) {
    /* ST 2084's published signals */
    check("PQ: 0 nits", near(port_hdr_pq(0), 0, 1e-5f));
    check("PQ: 100 nits is 0.508", near(port_hdr_pq(100), 0.5081f, 0.0005f));
    check("PQ: 203 nits is 0.581", near(port_hdr_pq(203), 0.5807f, 0.0005f));
    check("PQ: 1000 nits is 0.752", near(port_hdr_pq(1000), 0.7518f, 0.0005f));
    check("PQ: 10000 nits is 1", near(port_hdr_pq(10000), 1, 1e-4f));
    check("PQ: past its range held", port_hdr_pq(20000) <= 1.0001f && port_hdr_pq(-5) >= 0);
    int back = 1;
    for (float nits = 1; nits < 9000; nits *= 1.5f) {
        back &= near(port_hdr_from_pq(port_hdr_pq(nits)) / nits, 1, 0.01f);
    }
    check("PQ: back again", back);

    check("white is white", near(port_hdr_light(1, 2.2f), 1, 1e-6f) && near(port_hdr_light(1, 2.4f), 1, 1e-6f) &&
                                 port_hdr_light(0, 2.2f) == 0 && port_hdr_light(-1, 2.2f) == 0);
    int darker = 1;
    for (int i = 1; i < 255; i++) {
        darker = darker && port_hdr_light(i / 255.0f, port_gamma(PORT_GAMMA_CRT, PORT_GAMMA_MONITOR)) <
                               port_hdr_light(i / 255.0f, port_gamma(PORT_GAMMA_MONITOR, PORT_GAMMA_MONITOR));
    }
    check("a CRT's tones are darker under white", darker);
    check("automatic gamma, or an unknown one, is the window's own",
          port_gamma(PORT_GAMMA_AUTO, PORT_GAMMA_CRT) == 2.4f && port_gamma(PORT_GAMMA_AUTO, PORT_GAMMA_MONITOR) == 2.2f &&
              port_gamma(99, PORT_GAMMA_MONITOR) == 2.2f);
    check("a chosen gamma is that one in any window", port_gamma(PORT_GAMMA_MONITOR, PORT_GAMMA_CRT) == 2.2f &&
                                                          port_gamma(PORT_GAMMA_CRT, PORT_GAMMA_MONITOR) == 2.4f);

    const float whites[] = {80, 200, 400}, peaks[] = {400, 436, 800, 4000};
    int under = 1, exact = 1, rising = 1, above = 1;
    for (int w = 0; w < 3; w++) {
        for (int p = 0; p < 4; p++) {
            float before = -1, most = whites[w] * port_hdr_light(PORT_HDR_RANGE, port_gamma(PORT_GAMMA_CRT, PORT_GAMMA_MONITOR));
            for (float nits = 0; nits <= most; nits += most / 2000) {
                float out = port_hdr_roll_off(nits, whites[w], peaks[p]);
                under &= out <= peaks[p];
                rising &= out >= before;
                exact &= nits > whites[w] || out == nits;
                above &= nits <= whites[w] * 1.01f || peaks[p] <= whites[w] || out > whites[w];
                before = out;
            }
        }
    }
    check("roll-off: never over the peak", under);
    check("roll-off: never decreasing", rising);
    check("roll-off: up to white as it is", exact);
    check("roll-off: light above white stays above it", above);
    check("roll-off: a peak under white", port_hdr_roll_off(300, 400, 250) == 250);
    return failed != 0;
}
