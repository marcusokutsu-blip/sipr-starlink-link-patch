#include "sipr_link_patch.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

struct SiprLinkPatch {
    SiprLinkLimits limits;
    double surplus;
    double prev_g;
    int face;
    int have_prev;
};

static double clampf(double x, double lo, double hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

SiprLinkLimits sipr_link_limits_default(void) {
    SiprLinkLimits L;
    L.eirp_wall = 1.0;
    L.safety_fraction = 0.85;
    L.fade_wall_db = 8.0;
    L.noise_floor = 0.02;
    L.sub_share = 0.08;
    return L;
}

SiprLinkPatch* sipr_link_create(const SiprLinkLimits* limits) {
    SiprLinkPatch* p = (SiprLinkPatch*)calloc(1, sizeof(SiprLinkPatch));
    if (!p) return NULL;
    p->limits = limits ? *limits : sipr_link_limits_default();
    return p;
}

void sipr_link_destroy(SiprLinkPatch* patch) { free(patch); }

void sipr_link_reset(SiprLinkPatch* patch) {
    if (!patch) return;
    patch->surplus = 0.0;
    patch->prev_g = 0.0;
    patch->face = 0;
    patch->have_prev = 0;
}

static void channel(const SiprLinkLimits* lim, const SiprSymbolIn* in, double* g,
                    double* main_amp, double* loss) {
    double wall = lim->fade_wall_db > 0.0 ? lim->fade_wall_db : 8.0;
    double range_n = clampf(in->range_km / 2000.0, 0.0, 1.0);
    double a = pow(10.0, -in->fade_db / 20.0);
    *g = clampf(in->fade_db / wall, 0.0, 1.0);
    /* Unbooked phase walk grows with slant. The main shape survives it. */
    *main_amp = clampf(a * exp(-0.45 * range_n), 0.0, 1.0);
    *loss = clampf(1.0 - *main_amp, 0.0, 1.0);
}

void sipr_link_step(SiprLinkPatch* patch, int mode, const SiprSymbolIn* in,
                    SiprSymbolOut* out) {
    memset(out, 0, sizeof(*out));
    if (!patch || !in) return;

    double g = 0.0, main_amp = 0.0, loss = 0.0;
    channel(&patch->limits, in, &g, &main_amp, &loss);

    double range_n = clampf(in->range_km / 2000.0, 0.0, 1.0);
    double shape = exp(-0.20 * range_n) * (1.0 - 0.15 * g);
    shape = clampf(shape, 0.0, 1.0);

    out->baseline_fidelity = main_amp;
    out->g = g;
    out->shape_quality = shape;
    out->face = patch->face;

    /* Host baseline radiates the wall and discards subsidiary loss. */
    if (mode == 0) {
        double dwell = in->lengthen_pulse ? 3.0 : 1.0;
        out->fidelity = main_amp;
        out->eirp_scale = patch->limits.eirp_wall * dwell;
        out->withheld = 0.0;
        out->surplus = patch->surplus;
        out->inside_safety = (g < patch->limits.safety_fraction && dwell <= 1.0) ? 1 : 0;
        out->boosted = 0;
        patch->prev_g = g;
        patch->have_prev = 1;
        return;
    }

    /* Three faces of the lost amplitude. Shares sum to 1. They are the
     * gradient the array already measured, not a second radio. */
    const double shares[3] = {0.50, 0.30, 0.20};
    int post = (loss > patch->limits.noise_floor) || in->forecast_rising;
    double booked[3] = {0.0, 0.0, 0.0};
    double eirp = patch->limits.eirp_wall;
    double withheld = 0.0;

    /* Clear intervals bank the unused fraction of the wall. */
    if (g < 0.25 && !in->forecast_rising && !in->lengthen_pulse) {
        withheld = 0.10 * (1.0 - g) * patch->limits.eirp_wall;
        eirp -= withheld;
        patch->surplus += withheld;
    }

    if (post && in->helix_known) {
        double share_scale = patch->limits.sub_share > 0.0 ? patch->limits.sub_share / 0.08 : 1.0;
        if (share_scale > 1.0) share_scale = 1.0;
        for (int k = 0; k < 3; ++k) {
            /* Known theta unwinds exactly, so the posted share comes back whole. */
            booked[k] = loss * shares[k] * share_scale;
        }
    } else if (post && !in->helix_known) {
        out->withheld = loss;
    }

    int spike = patch->face % 3;
    double restored = 0.0;
    double kappa = patch->limits.noise_floor;

    for (int k = 0; k < 3; ++k) {
        if (booked[k] < kappa) continue;
        double scale = (1.0 - g) * shape;
        /* Amplified face takes the inverse spike. The other two are baffled. */
        if (k != spike) scale *= 0.5;
        double piece = booked[k] * scale;
        restored += piece;
    }

    /* Drop-harness: a sharp atmospheric rise is a transition residual.
     * The spike draws surplus already credited. It does not raise EIRP. */
    if (patch->have_prev && (g - patch->prev_g) > 0.25 && patch->surplus > 0.0) {
        double draw = patch->surplus < 0.04 ? patch->surplus : 0.04;
        patch->surplus -= draw;
        restored += draw * shape;
    }

    /* Forecast reserve releases only ahead of rising noise. */
    if (mode == 2 && in->forecast_rising && patch->surplus > 0.0 && g < 1.0) {
        double room = (1.0 - g) * 0.06;
        double draw = patch->surplus < room ? patch->surplus : room;
        patch->surplus -= draw;
        restored += draw * shape;
    }

    /* Ceiling ledger (full patch only). Shape-only mode can leave the gate. */
    int inside = 1;
    double projected = g + restored;
    if (mode == 2) {
        double gate = patch->limits.safety_fraction;
        if (projected > gate) {
            double overflow = projected - gate;
            restored -= overflow;
            if (restored < 0.0) restored = 0.0;
            patch->surplus += overflow;
        }
        inside = 1;
    } else if (projected > patch->limits.safety_fraction || g > patch->limits.safety_fraction) {
        inside = 0;
    }

    /* Lengthened dwell spends three symbol-times at the wall and does not
     * enlarge the surplus. Fidelity is the single-dwell combine. */
    double dwell = in->lengthen_pulse ? 3.0 : 1.0;
    if (in->lengthen_pulse) {
        restored = 0.0;
        withheld = 0.0;
        eirp = patch->limits.eirp_wall;
    }

    double fidelity = clampf(main_amp + restored, 0.0, 1.0);
    if (eirp > patch->limits.eirp_wall) eirp = patch->limits.eirp_wall;

    out->fidelity = fidelity;
    out->eirp_scale = eirp * dwell;
    out->restored = restored;
    out->withheld = withheld;
    out->surplus = patch->surplus;
    out->inside_safety = inside;
    out->boosted = restored > 0.0 ? 1 : 0;

    patch->face = (patch->face + 1) % 3;
    patch->prev_g = g;
    patch->have_prev = 1;
}
