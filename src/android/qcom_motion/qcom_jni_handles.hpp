// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#ifndef QCOM_JNI_HANDLES_HPP
#define QCOM_JNI_HANDLES_HPP

#include "qcom_motion.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <jni.h>
#include <limits>
#include <map>
#include <memory>
#include <mutex>

namespace qcom_jni {

struct BufferMethods {
    jmethodID position = nullptr;
    jmethodID limit = nullptr;
    jmethodID isReadOnly = nullptr;
};

inline bool resolveBufferMethods(JNIEnv *env, BufferMethods &out)
{
    static std::mutex mu;
    static std::atomic<bool> ready{false};
    static BufferMethods cached{};
    if (ready.load(std::memory_order_acquire)) {
        out = cached;
        return true;
    }
    std::lock_guard<std::mutex> lock(mu);
    if (ready.load(std::memory_order_relaxed)) {
        out = cached;
        return true;
    }
    jclass cls = env->FindClass("java/nio/Buffer");
    if (!cls || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (cls) env->DeleteLocalRef(cls);
        return false;
    }
    BufferMethods loaded{};
    loaded.position = env->GetMethodID(cls, "position", "()I");
    if (!env->ExceptionCheck()) loaded.limit = env->GetMethodID(cls, "limit", "()I");
    if (!env->ExceptionCheck()) loaded.isReadOnly = env->GetMethodID(cls, "isReadOnly", "()Z");
    env->DeleteLocalRef(cls);
    if (!loaded.position || !loaded.limit || !loaded.isReadOnly || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return false;
    }
    cached = loaded;
    ready.store(true, std::memory_order_release);
    out = cached;
    return true;
}

inline void *direct(JNIEnv *env, jobject buffer, jlong bytes, bool writable = false)
{
    if (!buffer || bytes < 0)
        return nullptr;
    jlong cap = env->GetDirectBufferCapacity(buffer);
    if (cap < bytes || uint64_t(cap) > SIZE_MAX)
        return nullptr;
    void *base = env->GetDirectBufferAddress(buffer);
    if (!base)
        return nullptr;
    BufferMethods methods{};
    if (!resolveBufferMethods(env, methods))
        return nullptr;
    jint pos = env->CallIntMethod(buffer, methods.position);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }
    jint lim = env->CallIntMethod(buffer, methods.limit);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }
    if (pos < 0 || lim < pos || jlong(lim) > cap || jlong(lim - pos) < bytes)
        return nullptr;
    if (writable) {
        bool readOnly = env->CallBooleanMethod(buffer, methods.isReadOnly) == JNI_TRUE;
        if (env->ExceptionCheck() || readOnly) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return nullptr;
        }
    }
    return static_cast<uint8_t *>(base) + static_cast<size_t>(pos);
}

inline float *directFloats(JNIEnv *env, jobject buffer, jlong bytes, bool writable = false)
{
    void *result = direct(env, buffer, bytes, writable);
    return result && reinterpret_cast<uintptr_t>(result) % alignof(float) == 0
        ? static_cast<float *>(result)
        : nullptr;
}

inline uint8_t *directBytes(JNIEnv *env, jobject buffer, jlong bytes, bool writable = false)
{
    return static_cast<uint8_t *>(direct(env, buffer, bytes, writable));
}

struct MotionRegistry {
    static constexpr size_t maxEntries = 64;
    std::mutex mutex;
    std::map<jlong, std::shared_ptr<QcomMotion>> entries;
    uint64_t sequence = 0;
};

inline MotionRegistry &motionRegistry()
{
    static MotionRegistry registry;
    return registry;
}

inline jlong registerMotion(QcomMotion *raw)
{
    if (!raw) return 0;
    std::shared_ptr<QcomMotion> owned;
    try {
        owned = std::shared_ptr<QcomMotion>(raw, qcom_motion_destroy);
    } catch (...) {
        // C++17 [util.smartptr.shared.const]: shared_ptr(raw, deleter) already invoked deleter on failure.
        return 0;
    }
    auto &reg = motionRegistry();
    try {
        std::lock_guard<std::mutex> lock(reg.mutex);
        if (reg.entries.size() >= MotionRegistry::maxEntries ||
            reg.sequence >= uint64_t(std::numeric_limits<int64_t>::max())) {
            return 0;
        }
        const jlong id = static_cast<jlong>(++reg.sequence);
        reg.entries.emplace(id, std::move(owned));
        return id;
    } catch (...) {
        return 0;
    }
}

inline std::shared_ptr<QcomMotion> acquireMotion(jlong handle)
{
    if (handle <= 0) return nullptr;
    auto &reg = motionRegistry();
    std::lock_guard<std::mutex> lock(reg.mutex);
    auto it = reg.entries.find(handle);
    return it == reg.entries.end() ? nullptr : it->second;
}

inline void destroyMotion(jlong handle)
{
    if (handle <= 0) return;
    std::shared_ptr<QcomMotion> removed;
    {
        auto &reg = motionRegistry();
        std::lock_guard<std::mutex> lock(reg.mutex);
        auto it = reg.entries.find(handle);
        if (it == reg.entries.end()) return;
        removed = std::move(it->second);
        reg.entries.erase(it);
    }
}

} // namespace qcom_jni

#endif
