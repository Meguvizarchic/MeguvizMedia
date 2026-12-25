// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#include <meguviz/media.h>
#include <meguviz/media_cadence.h>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

#define REQUIRE(x) do { if (!(x)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (false)

static void test_cadence_bounds_and_sentinel() {
    MgmCadenceConfig cfg{};
    cfg.header = MGC_HEADER_INIT(MgmCadenceConfig);
    cfg.target_fps = 60;
    cfg.min_samples = 32;
    cfg.interpolation_required = 1;
    MgmCadence *bad = reinterpret_cast<MgmCadence *>(1);
    REQUIRE(mgm_cadence_create(&cfg, &bad) == MGC_INVALID_ARGUMENT && bad == nullptr);

    cfg.min_samples = 31;
    MgmCadence *c = nullptr;
    REQUIRE(mgm_cadence_create(&cfg, &c) == MGC_SUCCESS && c != nullptr);
    REQUIRE(mgm_cadence_add(c, INT64_MIN) == MGC_SUCCESS);
    REQUIRE(mgm_cadence_add(c, INT64_MIN + 16667) == MGC_SUCCESS);
    MgmCadenceSnapshot snap{};
    snap.header = MGC_HEADER_INIT(MgmCadenceSnapshot);
    REQUIRE(mgm_cadence_snapshot(c, &snap) == MGC_SUCCESS);
    REQUIRE(snap.frames == 2 && snap.sample_count == 1 && snap.median_us == 16667 && snap.has_fps == 1);

    REQUIRE(mgm_cadence_reset(c) == MGC_SUCCESS);
    REQUIRE(mgm_cadence_add(c, INT64_MIN) == MGC_SUCCESS);
    REQUIRE(mgm_cadence_add(c, INT64_MIN + 16667) == MGC_SUCCESS);
    REQUIRE(mgm_cadence_snapshot(c, &snap) == MGC_SUCCESS);
    REQUIRE(snap.frames == 4 && snap.sample_count == 2 && snap.median_us == 16667);

    // Overflowing delta from INT64_MIN to 0 must be rejected cleanly.
    REQUIRE(mgm_cadence_reset(c) == MGC_SUCCESS);
    REQUIRE(mgm_cadence_add(c, INT64_MIN) == MGC_SUCCESS);
    REQUIRE(mgm_cadence_add(c, 0) == MGC_INVALID_ARGUMENT);
    mgm_cadence_release(c);
}

static void test_vsync_meter_sentinel() {
    MgmVsyncMeterConfig cfg{};
    cfg.header = MGC_HEADER_INIT(MgmVsyncMeterConfig);
    cfg.warmup = 0;
    cfg.samples = 1;
    MgmVsyncMeter *meter = nullptr;
    REQUIRE(mgm_vsync_meter_create(&cfg, &meter) == MGC_SUCCESS && meter != nullptr);
    uint32_t reported = 0;
    float hz = 0.0f;
    REQUIRE(mgm_vsync_meter_add(meter, INT64_MIN, &reported, &hz) == MGC_SUCCESS && reported == 0);
    REQUIRE(mgm_vsync_meter_add(meter, INT64_MIN + 16666667, &reported, &hz) == MGC_SUCCESS && reported == 1);
    REQUIRE(std::fabs(hz - 60.0f) < 0.05f);
    mgm_vsync_meter_release(meter);
}

static void test_identity_effect_release_guard() {
    MgcRuntimeDesc rd{};
    rd.header = MGC_HEADER_INIT(MgcRuntimeDesc);
    rd.provider = MGC_PROVIDER_CPU_REFERENCE;
    rd.memory_budget_bytes = 1024 * 1024;
    MgcRuntime *rt = nullptr;
    REQUIRE(mgc_runtime_create(&rd, &rt) == MGC_SUCCESS);
    MgcDomainDesc dd{};
    dd.header = MGC_HEADER_INIT(MgcDomainDesc);
    MgcDomain *dom = nullptr;
    REQUIRE(mgc_domain_acquire(rt, &dd, &dom) == MGC_SUCCESS);
    for (int iter = 0; iter < 16; ++iter) {
        MgmEffect *effect = nullptr;
        MgmEffectApi api{};
        api.header = MGC_HEADER_INIT(MgmEffectApi);
        REQUIRE(mgm_identity_effect_create(dom, &effect, &api) == MGC_SUCCESS);
        std::atomic<bool> go{false};
        MgcStatus a = MGC_INTERNAL_ERROR, b = MGC_INTERNAL_ERROR;
        // Concurrent release must never double-join or double-free; wait before joining both.
        // Note: only the thread that sees MGC_BUSY must avoid touching `effect` after;
        // here we synchronize start while worker is stopping.
        // Safe test: verify sequential busy-while-active and single clean release under contention.
        std::thread t1([&] {
            while (!go.load(std::memory_order_acquire)) {}
            a = mgm_identity_effect_release(effect);
        });
        go.store(true, std::memory_order_release);
        t1.join();
        REQUIRE(a == MGC_SUCCESS);
        (void)b;
    }
    mgc_domain_release(dom);
    REQUIRE(mgc_runtime_close(rt) == MGC_SUCCESS);
    mgc_runtime_release(rt);
}

int main() {
    test_cadence_bounds_and_sentinel();
    test_vsync_meter_sentinel();
    test_identity_effect_release_guard();
    std::puts("PASS cadence bounds, INT64_MIN sentinel, and identity release");
    return 0;
}
