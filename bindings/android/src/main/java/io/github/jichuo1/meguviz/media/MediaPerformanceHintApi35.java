// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

package io.github.jichuo1.meguviz.media;

import android.content.Context;
import android.os.PerformanceHintManager;
import android.os.WorkDuration;
import android.annotation.SuppressLint;
import android.annotation.TargetApi;

/** API 35 isolation: older runtimes never load WorkDuration or report a scalar fallback. */
@SuppressLint("UseRequiresApi")
@TargetApi(35)
final class MediaPerformanceHintApi35 implements AutoCloseable {
    private PerformanceHintManager.Session session;
    private final WorkDuration reusableDuration = new WorkDuration();

    private MediaPerformanceHintApi35(PerformanceHintManager.Session session) { this.session = session; }

    static MediaPerformanceHintApi35 wrap(PerformanceHintManager.Session created) {
        return created == null ? null : new MediaPerformanceHintApi35(created);
    }

    static MediaPerformanceHintApi35 create(Context context, long targetNs, int workerThreadId) {
        try {
            PerformanceHintManager manager = context.getSystemService(PerformanceHintManager.class);
            if (manager == null) return null;
            return wrap(manager.createHintSession(new int[]{workerThreadId}, targetNs));
        } catch (RuntimeException unavailable) {
            return null; // Optional power hints must never take down media playback.
        }
    }

    boolean report(MediaWorkDuration measurement) {
        PerformanceHintManager.Session current = session;
        if (current == null) return false;
        try {
            synchronized (reusableDuration) {
                reusableDuration.setWorkPeriodStartTimestampNanos(measurement.periodStartUptimeNanos);
                reusableDuration.setActualTotalDurationNanos(measurement.totalDurationNanos);
                reusableDuration.setActualCpuDurationNanos(measurement.cpuDurationNanos);
                reusableDuration.setActualGpuDurationNanos(measurement.gpuDurationNanos);
                current.reportActualWorkDuration(reusableDuration);
            }
            return true;
        } catch (RuntimeException unavailable) {
            return false;
        }
    }

    @Override public void close() {
        PerformanceHintManager.Session old = session;
        session = null;
        if (old != null) old.close();
    }
}
