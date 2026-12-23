// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

package io.github.jichuo1.meguviz.media.player;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.function.BooleanSupplier;

/** Allows one delayed retry; inactive clients do not run the action. */
final class DeferredRetry {
    interface Poster { boolean post(Runnable action, long delayMillis); }
    private final AtomicBoolean scheduled = new AtomicBoolean();

    void schedule(Poster poster, BooleanSupplier active, Runnable action) {
        if (!scheduled.compareAndSet(false, true)) return;
        try {
            if (!poster.post(() -> {
                scheduled.set(false);
                if (active.getAsBoolean()) action.run();
            }, 250)) scheduled.set(false);
        } catch (RuntimeException | Error e) { scheduled.set(false); throw e; }
    }
}
