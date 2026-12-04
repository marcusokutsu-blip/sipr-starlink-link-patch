# SIPR Starlink-class link patch

C ABI post-processor for a host modem that already owns the phased array, the waveform, Doppler compensation, and the EIRP wall.

Not a SpaceX product. Not flight software. Fade, range, and the safety fraction are stand-ins so the battery can be read. The host keeps the license mask and the decision to radiate.

## What it does

Four faces: one main signal, three subsidiaries. Helix phase is a continuous family of `{id, C, τ, τC}`. No fifth face.

- Sender posts subsidiary gradient loss against the partner rotated by θ.
- Receiver unwinds θ, boosts at `(1 − G) · shape_quality`, and flattens onto the main.
- G is atmospheric fade over a stand-in wall. BER is not an input.
- Inverse spike alternates the amplified face. The other two are baffled.
- Unused wall fraction in clear air is surplus. A forecast releases it before the fade. A sharp rise draws it as a drop-harness. Net EIRP does not increase.
- Partner closed (helix unknown): leftover is booked, not boosted.
- A lengthened dwell is a negative control. It spends three symbol-times and does not beat the short pulse.

## Build

`g++` with C++17 is enough.

```sh
make test
```

## Call

```c
SiprLinkLimits lim = sipr_link_limits_default();
SiprLinkPatch* p = sipr_link_create(&lim);
SiprSymbolOut out;
sipr_link_step(p, 2, &in, &out); /* mode 2 = full patch */
sipr_link_destroy(p);
```

Mode 0 is the host baseline. Mode 1 is shape boost without the ceiling ledger. Mode 2 is the full patch.

## License

MIT. Copyright (c) 2026 Marcus Scott Okutsu.

House rules. Given first. Constitutive second. Open named. No fifth face. Software only.

Author: Marcus Scott Okutsu · Independent researcher · Fresno, California
