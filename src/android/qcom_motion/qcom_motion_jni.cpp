// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#include "qcom_motion.h"
#include "qcom_candidate_projection.h"
#include "qcom_jni_handles.hpp"

#include <cstdint>
#include <jni.h>

namespace {
constexpr jlong pixels = QCOM_MOTION_WIDTH * QCOM_MOTION_HEIGHT;
constexpr jlong cells = QCOM_MOTION_GRID_WIDTH * QCOM_MOTION_GRID_HEIGHT;
constexpr jlong candidateBytes = cells * 2 * QCOM_MOTION_CANDIDATE_COUNT * 4 * sizeof(float);
}

extern "C" JNIEXPORT jlong JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_create(JNIEnv *, jclass)
{
    return qcom_jni::registerMotion(qcom_motion_create(0));
}

extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_estimate(JNIEnv *env, jclass, jlong handle, jobject previous,
                                                              jobject current, jobject vectors, jobject confidence)
{
    auto motion = qcom_jni::acquireMotion(handle);
    if (!motion) return -1;
    auto *previousBytes = static_cast<const uint8_t *>(qcom_jni::direct(env, previous, pixels));
    auto *currentBytes = static_cast<const uint8_t *>(qcom_jni::direct(env, current, pixels));
    auto *vectorBytes = qcom_jni::directFloats(env, vectors, cells * 4 * sizeof(float), true);
    auto *confidenceBytes = confidence ? qcom_jni::directFloats(env, confidence, cells * 2 * sizeof(float), true) : nullptr;
    if (!previousBytes || !currentBytes || !vectorBytes || (confidence && !confidenceBytes))
        return -1;
    return qcom_motion_estimate(motion.get(), previousBytes, currentBytes,
                                vectorBytes, confidenceBytes, nullptr);
}

extern "C" JNIEXPORT void JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_destroy(JNIEnv *, jclass, jlong handle)
{
    qcom_jni::destroyMotion(handle);
}

extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_estimateCandidates(
    JNIEnv *env, jclass, jlong handle, jobject previous, jobject current, jobject vectors,
    jobject confidence, jobject candidates)
{
    auto motion = qcom_jni::acquireMotion(handle);
    if (!motion) return -1;
    const auto *previousBytes = static_cast<const uint8_t *>(qcom_jni::direct(env, previous, pixels));
    const auto *currentBytes = static_cast<const uint8_t *>(qcom_jni::direct(env, current, pixels));
    auto *vectorBytes = qcom_jni::directFloats(env, vectors, cells * 4 * sizeof(float), true);
    auto *confidenceBytes = confidence ? qcom_jni::directFloats(env, confidence, cells * 2 * sizeof(float), true) : nullptr;
    auto *candidateOutput = qcom_jni::directFloats(env, candidates, candidateBytes, true);
    if (!previousBytes || !currentBytes || !vectorBytes || !candidateOutput || (confidence && !confidenceBytes))
        return -1;
    return qcom_motion_estimate_candidates(motion.get(), previousBytes,
        currentBytes, vectorBytes, confidenceBytes, candidateOutput, nullptr, QCOM_MOTION_CANDIDATE_WIDE);
}

extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_estimateExtended(
    JNIEnv *env, jclass, jlong handle, jobject previous, jobject current, jobject vectors,
    jobject confidence, jobject candidates, jobject staticMask, jobject visibility)
{
    auto motion = qcom_jni::acquireMotion(handle);
    if (!motion) return -1;
    const auto *previousBytes = static_cast<const uint8_t *>(qcom_jni::direct(env, previous, pixels));
    const auto *currentBytes = static_cast<const uint8_t *>(qcom_jni::direct(env, current, pixels));
    auto *vectorBytes = qcom_jni::directFloats(env, vectors, cells * 4 * sizeof(float), true);
    auto *confidenceBytes = confidence ? qcom_jni::directFloats(env, confidence, cells * 2 * sizeof(float), true) : nullptr;
    auto *candidateOutput = candidates ? qcom_jni::directFloats(env, candidates, candidateBytes, true) : nullptr;
    auto *maskOutput = staticMask ? qcom_jni::directBytes(env, staticMask, QCOM_MOTION_STATIC_BYTES, true) : nullptr;
    auto *visibilityOutput = visibility
        ? qcom_jni::directFloats(env, visibility, QCOM_MOTION_VISIBILITY_FLOATS * sizeof(float), true) : nullptr;
    if (!previousBytes || !currentBytes || !vectorBytes ||
        (confidence && !confidenceBytes) || (candidates && !candidateOutput) ||
        (staticMask && !maskOutput) || (visibility && !visibilityOutput))
        return -1;
    return qcom_motion_estimate_extended(motion.get(), previousBytes,
        currentBytes, vectorBytes, confidenceBytes, candidateOutput, maskOutput, visibilityOutput,
        nullptr, QCOM_MOTION_CANDIDATE_WIDE);
}

extern "C" JNIEXPORT void JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_setSubpixel(JNIEnv *, jclass, jlong handle, jboolean enabled)
{
    auto motion = qcom_jni::acquireMotion(handle);
    if (motion) qcom_motion_set_subpixel(motion.get(), enabled ? 1 : 0);
}

/* Runtime static-classification thresholds, in thousandths of a normalized luma
 * code value.  Returns 0 on success and -1 when the values are rejected. */
extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_setStaticThresholds(
    JNIEnv *, jclass, jlong handle, jint thresholdMilli, jint neighborMilli)
{
    auto motion = qcom_jni::acquireMotion(handle);
    if (!motion || thresholdMilli <= 0 || neighborMilli < thresholdMilli) return -1;
    return qcom_motion_set_static_thresholds(motion.get(), thresholdMilli, neighborMilli);
}

/* Opt-in consumption of the static classification at warp time. */
extern "C" JNIEXPORT void JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_setStaticGate(
    JNIEnv *, jclass, jlong handle, jboolean enabled)
{
    auto motion = qcom_jni::acquireMotion(handle);
    if (motion) qcom_motion_set_static_gate(motion.get(), enabled ? 1 : 0);
}

/* Cost reducers.  Mode 1 (the default when this module is enabled) runs the
 * parallel top-two reduction and is byte-identical in output to the unreduced
 * pipeline; pass enabled=false to fall back to mode 0 explicitly.  The third
 * argument is the parent-confidence cut in thousandths used by the
 * alternate-hypothesis gate;
 * pass 250 for the validated default.  Returns 0 on success, -1 on a null
 * handle or an out-of-range cut. */
extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_setAdaptive(
    JNIEnv *, jclass, jlong handle, jboolean enabled, jint confidenceMilli)
{
    auto motion = qcom_jni::acquireMotion(handle);
    if (!motion) return -1;
    return qcom_motion_set_adaptive(motion.get(), enabled ? 1 : 0, confidenceMilli);
}

/* Compact-to-atlas projection consumed by the warp's candidate sampler.  The
 * signature and semantics are the frozen ones, so the Java side is unchanged. */
extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_prepareCandidates(
    JNIEnv *env, jclass, jobject raw, jobject atlas)
{
    return qcom_prepare_candidates(qcom_jni::directFloats(env, raw, QCOM_ATLAS_RAW_FLOATS * sizeof(float)),
                                   qcom_jni::directFloats(env, atlas, QCOM_ATLAS_FLOATS * sizeof(float), true));
}
