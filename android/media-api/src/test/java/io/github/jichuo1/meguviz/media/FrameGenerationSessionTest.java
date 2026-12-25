// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

package io.github.jichuo1.meguviz.media;

import java.io.IOException;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.nio.file.FileSystemException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.concurrent.atomic.AtomicInteger;
import org.junit.Test;
import static org.junit.Assert.*;

public class FrameGenerationSessionTest {
    private static final class Backend implements WindowBackend {
        long submitted, cancelled;
        int draws, releases, closeCalls, cancelCalls;
        boolean busyOnClose, inputsReady = true, refuse;
        Completion completion;

        @Override public Object capture(int oes, float[] transform, long sourceId, long ptsUs) { return new Object(); }
        @Override public boolean inputsReady(Object left, Object right) { return inputsReady; }
        @Override public long submit(Object left, Object right, long deadlineNs) { return refuse ? 0 : ++submitted; }
        @Override public void cancel(long jobId) { cancelled = jobId; cancelCalls++; }
        @Override public Completion poll() { Completion result = completion; completion = null; return result; }
        @Override public void draw(Object frame, int width, int height) { draws++; }
        @Override public void release(Object frame) { releases++; }
        @Override public void close() {
            closeCalls++;
            if (busyOnClose) throw new Backpressure(-7);
        }
        void complete(int kind) { completion = new Completion(submitted, 0, kind, new Object(), 3); }
    }

    private final FrameGenerationProfile profile = new FrameGenerationProfile(1280, 720, 1, 1, true, 33, 16, 24);
    private final Backend backend = new Backend();
    private long now = 1000;
    private final FrameGenerationSession session = new FrameGenerationSession(
        profile.qualify(FrameGenerationProfile.Backend.QCOM_AHB, 20), backend, () -> now);

    @Test public void submissionDecisionDistinguishesDeadlineReadinessAndPressure() {
        Object left = session.capture(1, null, 1, 0);
        Object right = session.capture(1, null, 2, 33);
        assertEquals(FrameGenerationSession.Decision.DEADLINE, session.trySubmit(left, right, now + 19).decision);
        backend.refuse = true;
        backend.inputsReady = false;
        assertEquals(FrameGenerationSession.Decision.INPUT_NOT_READY, session.trySubmit(left, right, now + 20).decision);
        backend.inputsReady = true;
        assertEquals(FrameGenerationSession.Decision.BACKEND_REJECTED, session.trySubmit(left, right, now + 20).decision);
        assertEquals(0, session.submit(left, right, now + 20));
        backend.refuse = false;
        FrameGenerationSession.Submission accepted = session.trySubmit(left, right, now + 20);
        assertEquals(FrameGenerationSession.Decision.ACCEPTED, accepted.decision);
        assertEquals(1, accepted.jobId);
        assertEquals(FrameGenerationSession.Decision.IN_FLIGHT, session.trySubmit(left, right, now + 20).decision);
        backend.complete(2);
        session.release(session.poll().frame);
        session.release(left);
        session.release(right);
        session.close();
    }

    @Test public void deadlineRequestsSingleCancellationAndPreservesRetirementSlot() {
        Object left = session.capture(1, null, 1, 0);
        Object right = session.capture(1, null, 2, 33);
        long deadline = now + 20;
        long job = session.submit(left, right, deadline);
        assertNull(session.poll());
        assertEquals(0, backend.cancelCalls);
        now = deadline;
        assertNull(session.poll());
        assertNull(session.poll());
        assertEquals(1, backend.cancelCalls);
        assertEquals(job, backend.cancelled);
        assertEquals(FrameGenerationSession.Decision.IN_FLIGHT, session.trySubmit(left, right, now + 24).decision);
        session.draw(right, 1280, 720);
        assertEquals(1, backend.draws);
        backend.completion = new WindowBackend.Completion(job, FrameGenerationSession.CANCELLED, 0, null, 3);
        assertEquals(FrameGenerationSession.DEADLINE_REJECTED, session.poll().status);
        assertEquals(2, session.submit(left, right, now + 24));
        session.release(left);
        session.release(right);
        session.close();
    }

    @Test public void lateWorkDoesNotPreventDrawingAnOriginal() {
        Object left = session.capture(1, null, 1, 0);
        Object right = session.capture(1, null, 2, 33);
        assertEquals(0, session.submit(left, right, now + 19));
        long deadline = now + 20;
        assertEquals(1, session.submit(left, right, deadline));
        assertEquals(0, session.submit(left, right, deadline));
        backend.complete(2);
        now = deadline;
        WindowBackend.Completion output = session.poll();
        assertNull(output.frame);
        assertEquals(FrameGenerationSession.DEADLINE_REJECTED, output.status);
        assertThrows(IllegalArgumentException.class, () -> session.draw(right, 1920, 1080));
        session.draw(right, 1280, 720);
        assertEquals(1, backend.draws);
        session.release(left);
        session.release(right);
        assertEquals(3, backend.releases);
        session.close();
    }

    @Test public void scaledQcomWarpUsesSourceTexelsAndKeepsNativeShader() {
        String nativeSize = GlesMotionWarp.warpFragment(1280, 720, 0);
        assertSame(nativeSize, GlesMotionWarp.warpFragment(1280, 720, 1280, 720, 0));
        String scaled = GlesMotionWarp.warpFragment(1280, 720, 1920, 1080, 0);
        assertTrue(scaled.contains("uv * vec2(1280.0, 720.0)"));
        assertTrue(scaled.contains("ivec2(1279, 719)"));
        assertFalse(scaled.contains("ivec2 pixel = ivec2(gl_FragCoord.xy);"));
    }

    @Test public void seekSuppressesOldOutputAndAllowsNewFramesAfterRetirement() {
        Object left = session.capture(1, null, 4, 90);
        Object right = session.capture(1, null, 5, 123);
        assertEquals(1, session.submit(left, right, now + 24));
        session.invalidate();
        assertEquals(1, backend.cancelled);
        assertThrows(IllegalArgumentException.class, () -> session.draw(right, 1280, 720));
        session.release(left);
        session.release(right);

        Object nextLeft = session.capture(1, null, 6, 0);
        Object nextRight = session.capture(1, null, 7, 33);
        assertEquals(0, session.submit(nextLeft, nextRight, now + 24));
        backend.complete(2);
        assertEquals(FrameGenerationSession.CANCELLED, session.poll().status);
        assertEquals(2, session.submit(nextLeft, nextRight, now + 24));
        backend.complete(2);
        Object output = session.poll().frame;
        assertNotNull(output);
        session.draw(output, 1280, 720);
        now += 24;
        assertThrows(WindowBackend.Backpressure.class, () -> session.draw(output, 1280, 720));
        session.release(output);
        session.release(nextLeft);
        session.release(nextRight);
        assertEquals(6, backend.releases);
        session.close();
    }

    @Test public void bypassAndRetirementKeepBackendOwnershipExplicit() {
        Object left = session.capture(1, null, 1, 0);
        Object right = session.capture(1, null, 2, 33);
        assertEquals(1, session.submit(left, right, now + 24));
        backend.complete(4);
        assertNull(session.poll().frame);
        assertThrows(IllegalStateException.class, session::close);
        assertEquals(0, backend.closeCalls);
        session.release(left);
        session.release(right);
        backend.busyOnClose = true;
        assertThrows(WindowBackend.Backpressure.class, session::close);
        assertThrows(IllegalStateException.class, () -> session.capture(1, null, 3, 66));
        backend.busyOnClose = false;
        session.close();
        session.close();
        assertEquals(2, backend.closeCalls);
    }

    @Test public void exposesQualificationModelId() {
        assertNull(session.modelId());
        FrameGenerationProfile.Qualification rifeV422 = profile.qualifyRife(
            AndroidMediaSession.AHB_HOST_WAIT, 8, 12, MediaNative.MODEL_RIFE_V4_22_LITE);
        FrameGenerationSession rifeSession = new FrameGenerationSession(rifeV422, new Backend(), () -> now);
        assertEquals(FrameGenerationProfile.Backend.RIFE, rifeSession.backend());
        assertEquals(MediaNative.MODEL_RIFE_V4_22_LITE, rifeSession.modelId());
        rifeSession.close();
    }

    @Test public void rejectsMinValueDeadlineSentinelWithoutTouchingBackend() {
        Object left = session.capture(1, null, 1, 0);
        Object right = session.capture(1, null, 2, 33);
        assertEquals(FrameGenerationSession.Decision.DEADLINE,
            session.trySubmit(left, right, Long.MIN_VALUE).decision);
        assertEquals(0, backend.submitted);
        session.release(left);
        session.release(right);
        session.close();
    }

    @Test public void loadValidatedAbsolutePathRejectsNullEmptyNulAndSymlink() throws Exception {
        assertThrows(IOException.class, () -> MediaRuntime.loadValidatedAbsolutePath(null));
        assertThrows(IOException.class, () -> MediaRuntime.loadValidatedAbsolutePath(""));
        assertThrows(IOException.class, () -> MediaRuntime.loadValidatedAbsolutePath("/tmp/bad\0lib.so"));
        Path dir = Files.createTempDirectory("mgm-runtime-path-test");
        try {
            Path real = Files.createFile(dir.resolve("libfake.so"));
            Path link = null;
            try {
                link = Files.createSymbolicLink(dir.resolve("liblink.so"), real);
            } catch (UnsupportedOperationException | FileSystemException ignored) {
                // Unprivileged Windows hosts without Developer Mode cannot create symlinks.
            }
            if (link != null) {
                Path symlinkPath = link;
                assertThrows(IOException.class, () -> MediaRuntime.loadValidatedAbsolutePath(symlinkPath.toAbsolutePath().toString()));
            }
        } finally {
            Files.deleteIfExists(dir.resolve("liblink.so"));
            Files.deleteIfExists(dir.resolve("libfake.so"));
            Files.deleteIfExists(dir);
        }
    }

    @Test public void preparationCancelDoesNotStealCommittingState() throws Exception {
        Constructor<AndroidMediaSession.Preparation> ctor = AndroidMediaSession.Preparation.class.getDeclaredConstructor(
            long.class, int.class, int.class, int.class, int.class, int.class, int.class, boolean.class, HostBridge.class);
        ctor.setAccessible(true);
        AndroidMediaSession.Preparation prep = ctor.newInstance(0L, 64, 64, 64, 64, 2,
            AndroidMediaSession.AHB_HOST_WAIT, false, null);
        Field stateField = AndroidMediaSession.Preparation.class.getDeclaredField("state");
        stateField.setAccessible(true);
        AtomicInteger state = (AtomicInteger) stateField.get(prep);
        state.set(AndroidMediaSession.Preparation.COMMITTING);
        assertEquals(0, prep.cancel());
        assertEquals(AndroidMediaSession.Preparation.COMMITTING, prep.status());

        state.set(AndroidMediaSession.Preparation.READY_TO_COMMIT);
        assertEquals(0, prep.cancel());
        assertEquals(AndroidMediaSession.Preparation.CANCELLED, prep.status());
    }
}
