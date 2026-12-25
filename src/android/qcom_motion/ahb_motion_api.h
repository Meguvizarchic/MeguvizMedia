// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#pragma once

#include <android/hardware_buffer.h>

struct QcomAhbFrame {
    unsigned slot;
    int acquireFd;  // Borrowed (the caller may reuse it for the adjacent frame pair).
};

#ifndef QCOM_MOTION_API
#if defined(__GNUC__) || defined(__clang__)
#define QCOM_MOTION_API __attribute__((visibility("default")))
#else
#define QCOM_MOTION_API
#endif
#endif

extern "C" {
QCOM_MOTION_API QcomMotion *qcom_motion_create_ahb(int metric);
QCOM_MOTION_API int qcom_motion_bind_luma_ahb(QcomMotion *motion, unsigned slot, AHardwareBuffer *buffer);
/* Success implies GPU release of both imports. A nonzero return must be
 * paired with a retirement check before either source allocation is reused. */
QCOM_MOTION_API int qcom_motion_estimate_ahb(QcomMotion *motion, QcomAhbFrame left, QcomAhbFrame right,
                            float *vectors, float *confidence, float *candidates,
                            QcomMotionTiming *timing, int candidateMode);
/* 1 = safe retirement, 0 = pending or uncertain, negative = invalid handle.
 * Device loss and failed submit are conservatively retained. */
QCOM_MOTION_API int qcom_motion_ahb_retired(QcomMotion *motion);
QCOM_MOTION_API int qcom_motion_ahb_test_pyramid(QcomMotion *motion, const uint8_t *previous, const uint8_t *current);
}

