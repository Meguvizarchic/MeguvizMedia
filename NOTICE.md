# 来源与资格范围

`src/core/timeline.cpp` 根据 Bilibili_Innocent_Lab 的 `FrameTimeline.kt` 移植。
原仓库使用 GPLv3；本项目保留同一许可文件。源身份和实际源码 SHA256 记录在 `artifacts/M0/source-inventory.json`。
本项目当前自有代码（含源自 `jichuo1` 独立提交之 `FrameTimeline.kt` 移植的 `src/core/timeline.cpp`）改按 AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict) (SPDX: LicenseRef-AGPLNC-3.0-Strict, see LICENSE) 交付。公开头文件不包含 ncnn、Android 或宿主私有类型。

identity effect 只保留内容 lease 与元数据，不生成 RIFE 推理结果，也不声称 GPU 加速。
HOST_WAIT、SYNC_FD、解码器 AHB、HDR、SurfaceControl 与实际 A/V 资格必须有单独设备证据；缺证据不加入支持清单。

可选双协议（2026-12-25）：本项目亦可选用 Apache 2.0-NC License（SPDX: LicenseRef-Apache-2.0-NC，见 LICENSE-APACHENC）。组合 SPDX：LicenseRef-AGPLNC-3.0-Strict OR LicenseRef-Apache-2.0-NC。第三方上游声明保持不变。
