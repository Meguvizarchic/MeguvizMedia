// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

package io.github.jichuo1.meguviz.media.player;

/** GL-thread-owned accounting; a lost device stays failed for this renderer. */
final class CompletionState {
    static final int DEVICE_LOST = -11;
    private int pending;
    private boolean deviceLost;

    void accepted() {
        if (deviceLost || pending == Integer.MAX_VALUE) throw new IllegalStateException("invalid completion state");
        ++pending;
    }
    void completed(long jobId, int status) {
        if (jobId != 0 && pending > 0) --pending;
        failed(status);
    }
    void failed(int status) { if (status == DEVICE_LOST) deviceLost = true; }
    void newEpoch() { pending = 0; }
    boolean needsPoll() { return pending > 0 && !deviceLost; }
    boolean deviceLost() { return deviceLost; }
}
