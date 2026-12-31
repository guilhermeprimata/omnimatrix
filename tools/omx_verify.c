/* OMNIMATRIX v1.0.0 - 200-Song 4-Track Groovebox Acoustic & Speaker-Safety Verifier */
#include "omx/engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double rms_db, peak, sub35_db, dc; int nans, clips; } omx_m_t;

static omx_m_t audit_song(uint32_t seed, bool rand_eng)
{
    static omx_engine_t eng;
    const uint32_t sr = 44118u;
    omx_engine_init(&eng, sr);
    eng.rng = seed;
    omx_gen_song_full(&eng.live, rand_eng, &eng.rng);
    omx_engine_sync_hardware(&eng);
    eng.playing = true;

    float blk[512];
    for (uint32_t w = 0u; w < sr / 512u; ++w) omx_engine_process(&eng, blk, 256u);

    omx_svf_t lp35; omx_svf_reset(&lp35); omx_svf_set_g(&lp35, omx_g_of(35.0f, 1.0f / (float)sr), 1.4142f);
    omx_m_t m; memset(&m, 0, sizeof(m));
    double e_tot = 0.0, e_sub = 0.0, dc_sum = 0.0;
    uint32_t rem = sr * 4u, cnt = 0u;
    while (rem > 0u) {
        uint32_t n = (rem > 256u) ? 256u : rem;
        omx_engine_process(&eng, blk, n);
        for (uint32_t i = 0u; i < n; ++i) {
            float l = blk[2u * i], r = blk[2u * i + 1u];
            if (!isfinite(l) || !isfinite(r)) { m.nans++; continue; }
            float a = fmaxf(fabsf(l), fabsf(r));
            if (a > m.peak) m.peak = a;
            if (a > 0.999f) m.clips++;
            float mono = 0.5f * (l + r);
            dc_sum += mono; e_tot += (double)mono * (double)mono;
            omx_svf_run(&lp35, mono); e_sub += (double)lp35.lp * (double)lp35.lp;
            cnt++;
        }
        rem -= n;
    }
    m.rms_db   = 10.0 * log10(e_tot / (double)(cnt ? cnt : 1u) + 1e-12);
    m.sub35_db = 10.0 * log10((e_sub + 1e-12) / (e_tot + 1e-12));
    m.dc       = fabs(dc_sum / (double)(cnt ? cnt : 1u));
    return m;
}

int main(void)
{
    int fails = 0;
    double min_r = 0.0, max_r = -99.0, worst_pk = 0.0, worst_sub = -99.0;
    printf("=== OMNIMATRIX v1.0.0: 200-Song 4-Track Open-Engine Acoustic Audit ===\n");
    for (int i = 0; i < 200; ++i) {
        omx_m_t m = audit_song(0x4F4D0001u + (uint32_t)i * 7919u, (i & 1) != 0);
        if (m.rms_db < min_r) min_r = m.rms_db;
        if (m.rms_db > max_r) max_r = m.rms_db;
        if (m.peak > worst_pk) worst_pk = m.peak;
        if (m.sub35_db > worst_sub) worst_sub = m.sub35_db;
        bool ok = (m.nans == 0) && (m.clips == 0) && (m.peak <= 0.985) &&
                  (m.rms_db >= -15.5 && m.rms_db <= -5.0) && (m.sub35_db <= -10.5) && (m.dc < 0.005);
        if (!ok) {
            printf("  [FAIL] #%03d rms=%6.2f pk=%.4f sub35=%6.2f dc=%.4f nans=%d\n",
                   i, m.rms_db, m.peak, m.sub35_db, m.dc, m.nans);
            fails++;
        }
    }
    printf("Summary (200 4-track songs, FM1 SPK): RMS=[%.2f .. %.2f] dBFS, MaxPeak=%.4f, WorstSub35=%.2f dB, Fails=%d\n",
           min_r, max_r, worst_pk, worst_sub, fails);
    if (fails > 0) return 1;
    printf("OMNIMATRIX v1.0.0 200-SONG ACOUSTIC VERIFY: 100%% PASS!\n");
    return 0;
}
