// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#include <meguviz/timeline.h>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<__LINE__<<" "<<#x<<std::endl;std::exit(1);}}while(0)
static void clock_result_reuse(){
    MgmPlannerConfig c{};c.header=MGC_HEADER_INIT(MgmPlannerConfig);c.target_fps=60;c.frame_window=4;c.max_clock_age_ns=250000000;c.max_clock_uncertainty_us=2000;
    MgmPlanner *p=nullptr;CHECK(mgm_planner_create(&c,&p)==MGC_SUCCESS);
    MgmEpoch epoch{1,1,1,1,1};MgmOfferResult result{};result.header=MGC_HEADER_INIT(MgmOfferResult);uint64_t generation=0;
    CHECK(mgm_planner_begin(p,&epoch,&generation,&result)==MGC_SUCCESS);
    CHECK(mgm_planner_offer(p,generation,10,1,&result)==MGC_SUCCESS&&result.accepted);
    MgmClockSnapshot clock{};clock.header=MGC_HEADER_INIT(MgmClockSnapshot);clock.speed=1;clock.discontinuity=1;clock.monotonic_ns=1;
    uint32_t state=0;CHECK(mgm_planner_clock(p,generation,&clock,&state,&result)==MGC_SUCCESS&&state==MGM_CLOCK_READY&&!result.accepted&&!result.discarded_count);
    result.accepted=1;clock.monotonic_ns=0;
    CHECK(mgm_planner_clock(p,generation,&clock,&state,&result)==MGC_SUCCESS&&state==MGM_CLOCK_STALE_SNAPSHOT&&!result.accepted&&!result.discarded_count);
    result.accepted=1;result.discarded_count=2;state=99;
    CHECK(mgm_planner_clock(p,0,&clock,&state,&result)==MGC_CANCELLED&&state==99&&!result.accepted&&!result.discarded_count);
    result.accepted=1;
    CHECK(mgm_planner_clock(p,generation,nullptr,&state,&result)==MGC_SUCCESS&&state==MGM_CLOCK_RESTART_REQUIRED&&!result.accepted&&result.discarded_count==1&&result.discarded_ids[0]==10);
    CHECK(mgm_planner_begin(p,&epoch,&generation,&result)==MGC_SUCCESS);
    CHECK(mgm_planner_offer(p,generation,20,2,&result)==MGC_SUCCESS&&result.accepted);
    clock.paused=1;CHECK(mgm_planner_clock(p,generation,&clock,&state,&result)==MGC_SUCCESS&&state==MGM_CLOCK_PAUSED_STATE&&!result.accepted&&!result.discarded_count);
    result.accepted=1;result.discarded_count=2;clock.paused=2;
    CHECK(mgm_planner_clock(p,generation,&clock,&state,&result)==MGC_INVALID_ARGUMENT&&result.accepted==1&&result.discarded_count==2);
    clock.paused=0;result.accepted=1;
    CHECK(mgm_planner_clock(p,generation,&clock,&state,&result)==MGC_SUCCESS&&state==MGM_CLOCK_RESTART_REQUIRED&&!result.accepted&&result.discarded_count==1&&result.discarded_ids[0]==20);
    result.accepted=1;result.discarded_count=2;clock.required_flags=1;
    CHECK(mgm_planner_clock(p,generation,&clock,&state,&result)==MGC_UNSUPPORTED_ABI&&result.accepted==1&&result.discarded_count==2);
    mgm_planner_release(p);
}
static void edge_hardening_cases(){
    // begin_target must preserve min_lead_ns <= max_lead and not mutate state on rejection.
    MgmPlannerConfig c{};c.header=MGC_HEADER_INIT(MgmPlannerConfig);c.target_fps=30;c.frame_window=4;
    c.max_clock_age_ns=250000000;c.max_clock_uncertainty_us=2000;c.max_lead_ns=0;c.min_lead_ns=20000000;
    MgmPlanner *p=nullptr;CHECK(mgm_planner_create(&c,&p)==MGC_SUCCESS);
    MgmEpoch epoch{1,1,1,1,1};MgmOfferResult o{};o.header=MGC_HEADER_INIT(MgmOfferResult);uint64_t gen=0;
    CHECK(mgm_planner_begin(p,&epoch,&gen,&o)==MGC_SUCCESS);
    CHECK(mgm_planner_offer(p,gen,7,1000,&o)==MGC_SUCCESS&&o.accepted);
    uint64_t bad_gen=999;o.discarded_count=0;
    CHECK(mgm_planner_begin_target(p,&epoch,120,&bad_gen,&o)==MGC_INVALID_ARGUMENT&&bad_gen==999&&o.discarded_count==0);
    // Existing buffered frame 7 must still be intact (duplicate offer returns accepted=0, discarded=0).
    CHECK(mgm_planner_offer(p,gen,7,1000,&o)==MGC_SUCCESS&&!o.accepted&&!o.discarded_count);
    // Valid target_fps=0 or 30 still succeeds and discards frame 7.
    CHECK(mgm_planner_begin_target(p,&epoch,0,&gen,&o)==MGC_SUCCESS&&o.discarded_count==1&&o.discarded_ids[0]==7);
    CHECK(mgm_planner_begin_target(p,&epoch,30,&gen,&o)==MGC_SUCCESS);
    // effective_delay rejects negative and non-finite speeds even when presentation_delay_ns == 0.
    int64_t delay=123;
    CHECK(mgm_planner_effective_delay(p,-1.0,0,&delay)==MGC_INVALID_ARGUMENT&&delay==123);
    CHECK(mgm_planner_effective_delay(p,-0.001,0,&delay)==MGC_INVALID_ARGUMENT&&delay==123);
    CHECK(mgm_planner_effective_delay(p,std::numeric_limits<double>::quiet_NaN(),0,&delay)==MGC_INVALID_ARGUMENT&&delay==123);
    CHECK(mgm_planner_effective_delay(p,std::numeric_limits<double>::infinity(),0,&delay)==MGC_INVALID_ARGUMENT&&delay==123);
    CHECK(mgm_planner_effective_delay(p,0.0,0,&delay)==MGC_SUCCESS&&delay==0);
    mgm_planner_release(p);

    // Exact INT64_MAX distance (pts=0, media=INT64_MAX) still matches nearest frame.
    MgmPlannerConfig maxc{};maxc.header=MGC_HEADER_INIT(MgmPlannerConfig);maxc.target_fps=60;maxc.frame_window=4;
    maxc.max_clock_age_ns=250000000;maxc.max_clock_uncertainty_us=2000;maxc.original_tolerance_us=INT64_MAX;
    CHECK(mgm_planner_create(&maxc,&p)==MGC_SUCCESS);
    CHECK(mgm_planner_begin(p,&epoch,&gen,&o)==MGC_SUCCESS);
    MgmClockSnapshot clk{};clk.header=MGC_HEADER_INIT(MgmClockSnapshot);clk.media_us=INT64_MAX;clk.monotonic_ns=0;clk.speed=1.0;clk.discontinuity=1;
    uint32_t st=0;CHECK(mgm_planner_clock(p,gen,&clk,&st,&o)==MGC_SUCCESS&&st==MGM_CLOCK_READY);
    CHECK(mgm_planner_offer(p,gen,42,0,&o)==MGC_SUCCESS&&o.accepted);
    MgmProposal prop{};prop.header=MGC_HEADER_INIT(MgmProposal);
    CHECK(mgm_planner_plan(p,gen,0,&prop)==MGC_SUCCESS&&prop.waiting_reason==0&&prop.mode==MGM_FRAME_ORIGINAL&&prop.before_id==42&&prop.after_id==42);
    mgm_planner_release(p);
}
int main(){clock_result_reuse();edge_hardening_cases();MgmPlannerConfig c{};c.header=MGC_HEADER_INIT(MgmPlannerConfig);c.target_fps=60;c.frame_window=4;c.max_clock_age_ns=250000000;c.max_clock_uncertainty_us=2000;MgmPlanner *p=nullptr;CHECK(mgm_planner_create(&c,&p)==MGC_SUCCESS);MgmEpoch epoch{1,1,1,1,1};MgmOfferResult o{};o.header=MGC_HEADER_INIT(MgmOfferResult);uint64_t generation;CHECK(mgm_planner_begin(p,&epoch,&generation,&o)==MGC_SUCCESS);MgmClockSnapshot clock{};clock.header=MGC_HEADER_INIT(MgmClockSnapshot);clock.speed=1;clock.discontinuity=1;uint32_t state;CHECK(mgm_planner_clock(p,generation,&clock,&state,&o)==MGC_SUCCESS&&state==MGM_CLOCK_READY);CHECK(mgm_planner_offer(p,generation,1,0,&o)==MGC_SUCCESS&&o.accepted);CHECK(mgm_planner_offer(p,generation,2,33333,&o)==MGC_SUCCESS&&o.accepted);MgmProposal proposal{};proposal.header=MGC_HEADER_INIT(MgmProposal);CHECK(mgm_planner_plan(p,generation,0,&proposal)==MGC_SUCCESS&&proposal.mode==MGM_FRAME_ORIGINAL);CHECK(mgm_planner_commit(p,&proposal,0)==MGC_SUCCESS);CHECK(mgm_planner_plan(p,generation,16666666,&proposal)==MGC_SUCCESS&&proposal.mode==MGM_FRAME_INFERRED);CHECK(proposal.before_id==1&&proposal.after_id==2&&proposal.media_us==16667);auto old=proposal;CHECK(mgm_planner_begin(p,&epoch,&generation,&o)==MGC_SUCCESS&&o.discarded_count==2);CHECK(mgm_planner_valid(p,&old,16666666)==MGC_CANCELLED);
    clock.monotonic_ns=20000000;CHECK(mgm_planner_clock(p,generation,&clock,&state,&o)==MGC_SUCCESS);clock.monotonic_ns=10000000;CHECK(mgm_planner_clock(p,generation,&clock,&state,&o)==MGC_SUCCESS&&state==MGM_CLOCK_STALE_SNAPSHOT);clock.monotonic_ns=30000000;clock.speed=2;CHECK(mgm_planner_clock(p,generation,&clock,&state,&o)==MGC_SUCCESS&&state==MGM_CLOCK_RESTART_REQUIRED);CHECK(mgm_planner_plan(p,generation,30000000,&proposal)==MGC_SUCCESS&&proposal.waiting_reason==MGM_WAIT_STALE_LEASE);mgm_planner_release(p);
    int64_t ns;CHECK(mgm_ticks_to_ns(45000,{1,90000},&ns)==MGC_SUCCESS&&ns==500000000);
    CHECK(mgm_ticks_to_ns(10,{1000000000,1000000001},&ns)==MGC_SUCCESS&&ns==9999999990LL);
    CHECK(mgm_ticks_to_ns(2147483646,{2147483647,2147483647},&ns)==MGC_SUCCESS&&ns==2147483646000000000LL);
    CHECK(mgm_ticks_to_ns(9223372036LL,{1,1},&ns)==MGC_SUCCESS&&ns==9223372036000000000LL);
    CHECK(mgm_ticks_to_ns(INT64_MAX,{1,1000000000},&ns)==MGC_SUCCESS&&ns==INT64_MAX);
    ns=123;CHECK(mgm_ticks_to_ns(9223372037LL,{1,1},&ns)==MGC_INVALID_ARGUMENT&&ns==123);
    CHECK(mgm_ticks_to_ns(INT64_MAX,{1,1},&ns)==MGC_INVALID_ARGUMENT);CHECK(mgm_ticks_to_ns(-1,{1,1},&ns)==MGC_INVALID_ARGUMENT);CHECK(mgm_ticks_to_ns(1,{1,0},&ns)==MGC_INVALID_ARGUMENT);std::cout<<"{\"result\":\"PASS\",\"epoch_stale_snapshot_speed_overflow\":true}"<<std::endl;}
