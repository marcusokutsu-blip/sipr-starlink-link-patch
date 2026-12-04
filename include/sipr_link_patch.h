#ifndef SIPR_LINK_PATCH_H
#define SIPR_LINK_PATCH_H

/*
 * SIPR Starlink-class link patch.
 *
 * Constitutive receiver/sender post-processor for a host that already has
 * a phased array, Doppler compensation, channel estimates, and an EIRP wall.
 * Four faces: one main signal and three subsidiaries. Helix phase is a
 * continuous family of the Klein maps {id, C, tau, tauC}. No fifth face.
 *
 * The patch never raises net EIRP. Boost is a receiver combine, drawn from
 * subsidiary gradient loss the host already measured, plus surplus credited
 * when the previous symbol sat under the wall. Atmospheric fade drives G.
 * Bit error rate is not an input.
 *
 * Stand-in limits. Not a SpaceX product. Not flight software.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SiprLinkPatch SiprLinkPatch;

typedef struct SiprLinkLimits {
    double eirp_wall;       /* normalized authorized EIRP, 1 = full wall */
    double safety_fraction; /* hard gate, fraction of the wall */
    double fade_wall_db;    /* G = fade_db / fade_wall_db */
    double noise_floor;     /* kappa: residuals below this are booked, not boosted */
    double sub_share;       /* each subsidiary's share of EIRP when a post is required */
} SiprLinkLimits;

typedef struct SiprSymbolIn {
    double fade_db;          /* host fade estimate, atmospheric */
    double range_km;         /* slant range, stand-in geometry */
    double helix_rad;        /* theta the array already applied */
    int helix_known;         /* 0: partner closed, book leftover, do not boost */
    int forecast_rising;     /* 0/1, from weather or ephemeris the host already has */
    int lengthen_pulse;      /* diagnostic only: 3-step dwell, no surplus */
} SiprSymbolIn;

typedef struct SiprSymbolOut {
    double fidelity;         /* reconstructible fraction of the main, 0..1 */
    double baseline_fidelity;
    double eirp_scale;       /* 0..1, never above the wall */
    double g;                /* atmospheric gradient residual */
    double shape_quality;
    double restored;         /* amplitude flattened back onto the main */
    double surplus;          /* recoverable credit after the step */
    double withheld;         /* EIRP not radiated on this symbol */
    int inside_safety;       /* 1 if the gate held */
    int boosted;
    int face;                /* subsidiary face that took the inverse spike, 0..2 */
} SiprSymbolOut;

SiprLinkLimits sipr_link_limits_default(void);

SiprLinkPatch* sipr_link_create(const SiprLinkLimits* limits);
void sipr_link_destroy(SiprLinkPatch* patch);
void sipr_link_reset(SiprLinkPatch* patch);

/* One symbol. mode 0 = host baseline, 1 = shape boost without the ceiling
 * ledger, 2 = full patch (ceiling ledger, inverse spike, drop-harness,
 * forecast reserve). */
void sipr_link_step(SiprLinkPatch* patch, int mode, const SiprSymbolIn* in,
                    SiprSymbolOut* out);

#ifdef __cplusplus
}
#endif

#endif
