// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

package io.github.jichuo1.meguviz.media;

/** Decoder thread exit alone does not acknowledge native Surface producer retirement. */
final class CodecRetirement {
    private volatile boolean released;

    @FunctionalInterface private interface Release extends AutoCloseable {
        @Override void close();
    }

    void stopAndRelease(Runnable stop, Runnable release) {
        try (Release confirm = () -> {
            if (release != null) release.run();
            released = true;
        }) {
            if (stop != null) stop.run();
        }
    }

    boolean proven() { return released; }
}
