#include "sipr_link_patch.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Stand-in contact. Fade and range are not a Starlink link budget. */

struct Scene {
    const char* name;
    double fade_db;
    double range_km;
    int forecast;
    int sharp_from_clear;
};

static const Scene kScenes[] = {
    {"clear short", 0.4, 500.0, 0, 0},
    {"clear long", 0.6, 1600.0, 0, 0},
    {"heavy rain short", 2.5, 700.0, 0, 0},
    {"heavy rain long", 3.0, 1700.0, 0, 0},
    {"near wall", 6.0, 800.0, 0, 0},
    {"long near wall", 6.2, 1800.0, 0, 0},
    {"sharp rise", 4.5, 900.0, 0, 1},
    {"forecast rain", 3.0, 1500.0, 1, 0},
};

static int fail(const char* msg) {
    fprintf(stderr, "FAIL %s\n", msg);
    return 1;
}

static void run_scene(int mode, const Scene* s, int preamble_clear, SiprSymbolOut* out) {
    SiprLinkLimits lim = sipr_link_limits_default();
    SiprLinkPatch* p = sipr_link_create(&lim);
    SiprSymbolIn in;
    memset(&in, 0, sizeof(in));
    in.helix_known = 1;
    in.helix_rad = 0.35;

    if (preamble_clear) {
        in.fade_db = 0.3;
        in.range_km = 600.0;
        in.forecast_rising = 0;
        for (int i = 0; i < 4; ++i) sipr_link_step(p, mode, &in, out);
    }
    if (s->sharp_from_clear) {
        in.fade_db = 0.3;
        in.range_km = s->range_km;
        in.forecast_rising = 0;
        sipr_link_step(p, mode, &in, out);
    }

    in.fade_db = s->fade_db;
    in.range_km = s->range_km;
    in.forecast_rising = s->forecast;
    in.lengthen_pulse = 0;
    sipr_link_step(p, mode, &in, out);
    sipr_link_destroy(p);
}

int main(void) {
    const int n = (int)(sizeof(kScenes) / sizeof(kScenes[0]));
    int inside_shape = 0, inside_full = 0;
    double sum_base = 0, sum_shape = 0, sum_full = 0;
    double sum_eirp_full = 0, sum_eirp_base = 0;
    double rain_base = 0, rain_full = 0;
    double wall_base = 0, wall_full = 0;
    int rain_n = 0, wall_n = 0;

    printf("SIPR link patch demo \u2014 stand-in channel, not a flight budget\n");
    printf("Modes: baseline | shape-only | full patch\n\n");
    printf("%-18s %8s %8s %8s %8s %8s %s\n",
           "scene", "base", "shape", "full", "eirp", "G", "gate");

    for (int i = 0; i < n; ++i) {
        SiprSymbolOut b, s, f;
        int pre = kScenes[i].forecast ? 1 : 0;
        run_scene(0, &kScenes[i], pre, &b);
        run_scene(1, &kScenes[i], pre, &s);
        run_scene(2, &kScenes[i], pre, &f);
        printf("%-18s %8.3f %8.3f %8.3f %8.3f %8.3f %s\n",
               kScenes[i].name, b.fidelity, s.fidelity, f.fidelity, f.eirp_scale, f.g,
               f.inside_safety ? "inside" : "OUT");
        sum_base += b.fidelity;
        sum_shape += s.fidelity;
        sum_full += f.fidelity;
        sum_eirp_base += b.eirp_scale;
        sum_eirp_full += f.eirp_scale;
        inside_shape += s.inside_safety;
        inside_full += f.inside_safety;
        if (kScenes[i].fade_db >= 2.0 && kScenes[i].fade_db <= 3.5) {
            rain_base += b.fidelity;
            rain_full += f.fidelity;
            rain_n += 1;
        }
        if (kScenes[i].fade_db >= 6.0) {
            wall_base += b.fidelity;
            wall_full += f.fidelity;
            wall_n += 1;
        }
    }

    printf("\nmean fidelity   baseline %.3f   shape %.3f   full %.3f\n",
           sum_base / n, sum_shape / n, sum_full / n);
    printf("mean EIRP scale baseline %.3f   full %.3f   (wall is 1)\n",
           sum_eirp_base / n, sum_eirp_full / n);
    printf("inside safety   shape %d/%d   full %d/%d\n", inside_shape, n, inside_full, n);
    if (rain_n) {
        printf("heavy-rain mean baseline %.3f   full %.3f\n",
               rain_base / rain_n, rain_full / rain_n);
    }
    if (wall_n) {
        printf("near-wall mean  baseline %.3f   full %.3f\n",
               wall_base / wall_n, wall_full / wall_n);
    }

    /* Lengthened dwell versus short pulse plus surplus, one rain symbol
     * after a clear preamble. */
    SiprLinkLimits lim = sipr_link_limits_default();
    SiprLinkPatch* p = sipr_link_create(&lim);
    SiprSymbolIn in;
    SiprSymbolOut step, lengthened, shortp;
    memset(&in, 0, sizeof(in));
    in.helix_known = 1;
    in.helix_rad = 0.35;
    in.fade_db = 0.3;
    in.range_km = 600.0;
    for (int i = 0; i < 4; ++i) sipr_link_step(p, 2, &in, &step);
    in.fade_db = 3.0;
    in.range_km = 1500.0;
    in.forecast_rising = 1;
    sipr_link_step(p, 2, &in, &shortp);
    sipr_link_destroy(p);

    p = sipr_link_create(&lim);
    in.forecast_rising = 0;
    in.lengthen_pulse = 1;
    in.fade_db = 3.0;
    in.range_km = 1500.0;
    sipr_link_step(p, 2, &in, &lengthened);
    sipr_link_destroy(p);

    double per_j_short = shortp.fidelity / shortp.eirp_scale;
    double per_j_long = lengthened.fidelity / lengthened.eirp_scale;
    printf("\nshort pulse + surplus   fidelity %.3f   eirp-time %.3f   per joule %.3f\n",
           shortp.fidelity, shortp.eirp_scale, per_j_short);
    printf("lengthened pulse        fidelity %.3f   eirp-time %.3f   per joule %.3f\n",
           lengthened.fidelity, lengthened.eirp_scale, per_j_long);

    /* Partner closed: no boost. */
    p = sipr_link_create(&lim);
    memset(&in, 0, sizeof(in));
    in.fade_db = 3.0;
    in.range_km = 1500.0;
    in.helix_known = 0;
    SiprSymbolOut closed;
    sipr_link_step(p, 2, &in, &closed);
    sipr_link_destroy(p);
    printf("partner closed          fidelity %.3f   restored %.3f (boost withheld)\n",
           closed.fidelity, closed.restored);

    int rc = 0;
    if (!(sum_full > sum_base)) rc = fail("full patch did not raise mean fidelity");
    if (!(sum_eirp_full <= sum_eirp_base + 1e-9)) rc = fail("full patch raised EIRP");
    if (!(inside_full == n)) rc = fail("full patch left the safety gate");
    if (!(per_j_short > per_j_long)) rc = fail("lengthened pulse beat short pulse per joule");
    if (!(closed.restored < 1e-12)) rc = fail("partner-closed path boosted");
    if (!(shortp.eirp_scale <= 1.0 + 1e-12)) rc = fail("eirp scale above the wall");

    /* EIRP monotonicity on a direct step. */
    p = sipr_link_create(&lim);
    memset(&in, 0, sizeof(in));
    in.helix_known = 1;
    in.fade_db = 1.0;
    in.range_km = 800.0;
    sipr_link_step(p, 2, &in, &step);
    sipr_link_destroy(p);
    if (!(step.eirp_scale <= 1.0)) rc = fail("single step eirp");

    if (rc == 0) printf("\nlocks held\n");
    return rc;
}
