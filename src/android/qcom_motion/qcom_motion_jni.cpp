// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#include "qcom_motion.h"
#include "qcom_candidate_projection.h"

#include <atomic>
#include <cstdint>
#include <jni.h>

namespace {
constexpr jlong pixels = QCOM_MOTION_WIDTH * QCOM_MOTION_HEIGHT;
constexpr jlong cells = QCOM_MOTION_GRID_WIDTH * QCOM_MOTION_GRID_HEIGHT;
constexpr jlong candidateBytes = cells * 2 * QCOM_MOTION_CANDIDATE_COUNT * 4 * sizeof(float);

jmethodID bufferIsReadOnlyMethod(JNIEnv *env)
{
    static std::atomic<jmethodID> cached{nullptr};
    jmethodID method = cached.load(std::memory_order_acquire);
    if (method) return method;
    jclass cls = env->FindClass("java/nio/Buffer");
    if (!cls || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (cls) env->DeleteLocalRef(cls);
        return nullptr;
    }
    method = env->GetMethodID(cls, "isReadOnly", "()Z");
    env->DeleteLocalRef(cls);
    if (!method || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return nullptr;
    }
    cached.store(method, std::memory_order_release);
    return method;
}

void *direct(JNIEnv *env, jobject buffer, jlong bytes, bool writable = false)
{
    if (!buffer || env->GetDirectBufferCapacity(buffer) < bytes)
        return nullptr;
    void *address = env->GetDirectBufferAddress(buffer);
    if (!address) return nullptr;
    if (writable) {
        jmethodID method = bufferIsReadOnlyMethod(env);
        bool readOnly = !method || env->CallBooleanMethod(buffer, method);
        if (env->ExceptionCheck() || readOnly) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return nullptr;
        }
    }
    return address;
}

float *directFloats(JNIEnv *env, jobject buffer, jlong bytes, bool writable = false)
{
    auto *result = static_cast<float *>(direct(env, buffer, bytes, writable));
    return reinterpret_cast<uintptr_t>(result) % alignof(float) == 0 ? result : nullptr;
}

uint8_t *directBytes(JNIEnv *env, jobject buffer, jlong bytes, bool writable = false)
{
    return static_cast<uint8_t *>(direct(env, buffer, bytes, writable));
}
}

extern "C" JNIEXPORT jlong JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_create(JNIEnv *, jclass)
{
    return reinterpret_cast<jlong>(qcom_motion_create(0));
}

extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_estimate(JNIEnv *env, jclass, jlong handle, jobject previous,
                                                              jobject current, jobject vectors, jobject confidence)
{
    auto *previousBytes = static_cast<const uint8_t *>(direct(env, previous, pixels));
    auto *currentBytes = static_cast<const uint8_t *>(direct(env, current, pixels));
    auto *vectorBytes = static_cast<float *>(direct(env, vectors, cells * 4 * sizeof(float), true));
    auto *confidenceBytes = static_cast<float *>(direct(env, confidence, cells * 2 * sizeof(float), true));
    if ((confidence && !confidenceBytes) ||
        (vectorBytes && reinterpret_cast<uintptr_t>(vectorBytes) % alignof(float)) ||
        (confidenceBytes && reinterpret_cast<uintptr_t>(confidenceBytes) % alignof(float)))
        return -1;
    return qcom_motion_estimate(reinterpret_cast<QcomMotion *>(handle), previousBytes, currentBytes,
                                vectorBytes, confidenceBytes, nullptr);
}

extern "C" JNIEXPORT void JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_destroy(JNIEnv *, jclass, jlong handle)
{
    qcom_motion_destroy(reinterpret_cast<QcomMotion *>(handle));
}

extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_estimateCandidates(
    JNIEnv *env, jclass, jlong handle, jobject previous, jobject current, jobject vectors,
    jobject confidence, jobject candidates)
{
    const auto *previousBytes = static_cast<const uint8_t *>(direct(env, previous, pixels));
    const auto *currentBytes = static_cast<const uint8_t *>(direct(env, current, pixels));
    auto *vectorBytes = directFloats(env, vectors, cells * 4 * sizeof(float), true);
    auto *confidenceBytes = directFloats(env, confidence, cells * 2 * sizeof(float), true);
    auto *candidateOutput = directFloats(env, candidates, candidateBytes, true);
    if (confidence && !confidenceBytes)
        return -1;
    return qcom_motion_estimate_candidates(reinterpret_cast<QcomMotion *>(handle), previousBytes,
        currentBytes, vectorBytes, confidenceBytes, candidateOutput, nullptr, QCOM_MOTION_CANDIDATE_WIDE);
}

extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_estimateExtended(
    JNIEnv *env, jclass, jlong handle, jobject previous, jobject current, jobject vectors,
    jobject confidence, jobject candidates, jobject staticMask, jobject visibility)
{
    const auto *previousBytes = static_cast<const uint8_t *>(direct(env, previous, pixels));
    const auto *currentBytes = static_cast<const uint8_t *>(direct(env, current, pixels));
    auto *vectorBytes = directFloats(env, vectors, cells * 4 * sizeof(float), true);
    auto *confidenceBytes = directFloats(env, confidence, cells * 2 * sizeof(float), true);
    auto *candidateOutput = candidates ? directFloats(env, candidates, candidateBytes, true) : nullptr;
    auto *maskOutput = staticMask ? directBytes(env, staticMask, QCOM_MOTION_STATIC_BYTES, true) : nullptr;
    auto *visibilityOutput = visibility
        ? directFloats(env, visibility, QCOM_MOTION_VISIBILITY_FLOATS * sizeof(float), true) : nullptr;
    if ((confidence && !confidenceBytes) || (candidates && !candidateOutput) ||
        (staticMask && !maskOutput) || (visibility && !visibilityOutput))
        return -1;
    return qcom_motion_estimate_extended(reinterpret_cast<QcomMotion *>(handle), previousBytes,
        currentBytes, vectorBytes, confidenceBytes, candidateOutput, maskOutput, visibilityOutput,
        nullptr, QCOM_MOTION_CANDIDATE_WIDE);
}

extern "C" JNIEXPORT void JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_setSubpixel(JNIEnv *, jclass, jlong handle, jboolean enabled)
{
    qcom_motion_set_subpixel(reinterpret_cast<QcomMotion *>(handle), enabled ? 1 : 0);
}

/* Runtime static-classification thresholds, in thousandths of a normalized luma
 * code value.  Returns 0 on success and -1 when the values are rejected. */
extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_setStaticThresholds(
    JNIEnv *, jclass, jlong handle, jint thresholdMilli, jint neighborMilli)
{
    if (thresholdMilli <= 0 || neighborMilli < thresholdMilli) return -1;
    return qcom_motion_set_static_thresholds(reinterpret_cast<QcomMotion *>(handle), thresholdMilli, neighborMilli);
}

/* Opt-in consumption of the static classification at warp time. */
extern "C" JNIEXPORT void JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_setStaticGate(
    JNIEnv *, jclass, jlong handle, jboolean enabled)
{
    qcom_motion_set_static_gate(reinterpret_cast<QcomMotion *>(handle), enabled ? 1 : 0);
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
    return qcom_motion_set_adaptive(reinterpret_cast<QcomMotion *>(handle), enabled ? 1 : 0,
                                    confidenceMilli);
}

/* Compact-to-atlas projection consumed by the warp's candidate sampler.  The
 * signature and semantics are the frozen ones, so the Java side is unchanged. */
extern "C" JNIEXPORT jint JNICALL
Java_io_github_jichuo1_meguviz_media_QcomMotionNative_prepareCandidates(
    JNIEnv *env, jclass, jobject raw, jobject atlas)
{
    return qcom_prepare_candidates(directFloats(env, raw, QCOM_ATLAS_RAW_FLOATS * sizeof(float)),
                                   directFloats(env, atlas, QCOM_ATLAS_FLOATS * sizeof(float), true));
}
