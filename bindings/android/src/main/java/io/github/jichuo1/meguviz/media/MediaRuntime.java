// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

package io.github.jichuo1.meguviz.media;

import android.annotation.SuppressLint;
import android.os.Looper;
import java.io.File;
import java.io.IOException;

/** Explicit loading supports both packaged JNI and host-validated payloads. */
public final class MediaRuntime {
    private static volatile boolean attached;
    private MediaRuntime() {}

    public static synchronized void loadPackagedIdentity() {
        System.loadLibrary("meguviz_media_identity");
        attachAlreadyLoaded();
    }

    public static synchronized void loadPackaged() {
        System.loadLibrary("meguviz_media_rife_ncnn");
        attachAlreadyLoaded();
    }

    public static boolean isAttached() { return attached; }
    /** Configuration belongs to the engine and is copied into every later CPU
     * bridge or AHB effect plan. Recreate existing AndroidMediaSession objects
     * after draining them when changing a live engine's configuration. */
    public static int frameSetOptimizationFlags(long engine, int flags) {
        if (!attached) return 7;
        return MediaNative.frameSetOptimizationFlags(engine, flags);
    }
    public static int frameSetShaderpack(long engine, String rootDir, String canonicalManifestHash, String bindingsJson) {
        if (!attached) return 7;
        return MediaNative.frameSetShaderpack(engine, rootDir, canonicalManifestHash, bindingsJson);
    }

    /** The host validates artifact size/hash/receipt before invoking this method. */
    @SuppressLint("UnsafeDynamicallyLoadedCode")
    public static synchronized void loadValidatedAbsolutePath(String library) throws IOException {
        if (library == null || library.isEmpty() || library.indexOf('\0') >= 0) {
            throw new IOException("Expected an existing canonical native library path");
        }
        File file = new File(library);
        if (!file.isAbsolute() || !file.getCanonicalPath().equals(library) || !file.isFile()) {
            throw new IOException("Expected an existing canonical native library path");
        }
        System.load(library);
        attachAlreadyLoaded();
    }

    public static synchronized void attachAlreadyLoaded() {
        if (MediaNative.abiVersion() != 1) throw new LinkageError("Unsupported Media ABI");
        attached = true;
    }

    /** CPU/reference processing; call from a worker. Native output is a new array. */
    public static byte[] identityRgb(byte[] rgb, int width, int height, int stride) {
        if (!attached) throw new IllegalStateException("Attach the validated native library first");
        Looper main = Looper.getMainLooper();
        if (main != null && Looper.myLooper() == main) throw new IllegalStateException("Use a worker for frame processing");
        return MediaNative.identityRgb(rgb, width, height, stride);
    }
}
