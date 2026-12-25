// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

package io.github.jichuo1.meguviz.media;

import java.lang.reflect.Field;
import java.lang.reflect.Modifier;
import org.junit.Test;
import static org.junit.Assert.*;

public class Round2HardeningTest {
    @Test public void performanceHintApi35RejectsNullSessionWithoutAllocatingWrapper() {
        assertNull(MediaPerformanceHintApi35.wrap(null));
        assertNull(MediaPerformanceHintApi35.create(null, 16_666_667L, 1));
    }

    @Test public void glesMotionWarpLastDrawnIsVolatileForCrossThreadReads() throws Exception {
        Field field = GlesMotionWarp.class.getDeclaredField("lastDrawn");
        assertTrue("lastDrawn must be volatile across owner and renderOwner threads",
            Modifier.isVolatile(field.getModifiers()));
    }

    @Test public void compactLumaReadbackTracksClosedStateForIdempotentClose() throws Exception {
        Field closed = CompactLumaReadback.class.getDeclaredField("closed");
        assertEquals(boolean.class, closed.getType());
    }
}
