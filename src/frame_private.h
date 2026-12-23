// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#ifndef MEGUVIZ_MEDIA_FRAME_PRIVATE_H
#define MEGUVIZ_MEDIA_FRAME_PRIVATE_H
#include <meguviz/media.h>
#include <atomic>

/* The frame stays opaque in the public ABI. Optional attachments are written
 * before publication and remain immutable until the last frame reference. */
#if defined(MGR_ENABLE_JOB_OBSERVATION)
namespace mgm_detail {
struct FrameAttachment {
    const void *tag;
    void (*destroy)(FrameAttachment *) noexcept;
};
}
#endif
struct MgmFrame {
    std::atomic<uint32_t> refs{1};
    MgmFrameDesc desc{};
#if defined(MGR_ENABLE_JOB_OBSERVATION)
    mgm_detail::FrameAttachment *attachment=nullptr;
#endif
};
#endif
