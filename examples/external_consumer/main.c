// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#include <meguviz/timeline.h>
#include <stdio.h>
int main(void){int64_t ns=0;MgmRational tb={1,90000};if(mgm_ticks_to_ns(45000,tb,&ns)||ns!=500000000)return 1;printf("installed Media C consumer: 45000/90000 ticks = %lld ns\n",(long long)ns);return 0;}
