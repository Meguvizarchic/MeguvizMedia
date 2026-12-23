// Copyright (c) 2026 jichuo1
// SPDX-License-Identifier: LicenseRef-AGPLNC-3.0-Strict
//
// Licensed under the AGPL-3.0 + NO CLAUDE Strict License (AGPLNC-3.0-Strict).
// Access, use, training, evaluation, or feeding of this work by or into
// Anthropic, PBC or any Claude model/service is strictly prohibited under
// Part I of LICENSE. Part I controls absolutely over Part II.

#include <jni.h>
#include <meguviz/timeline.h>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
#include <array>

namespace {
struct Planner {
    MgmPlanner *core=nullptr;std::mutex mutex;std::map<uint64_t,int64_t> frames;
    ~Planner(){mgm_planner_release(core);}
    void discard(const MgmOfferResult &result){for(uint32_t i=0;i<result.discarded_count;++i)frames.erase(result.discarded_ids[i]);}
};
std::mutex registry_mutex;std::map<jlong,std::shared_ptr<Planner>> planners;uint64_t sequence=0;
std::shared_ptr<Planner> acquire(jlong handle){std::lock_guard<std::mutex> lock(registry_mutex);auto i=planners.find(handle);return i==planners.end()?nullptr:i->second;}
jlongArray array(JNIEnv *env,const jlong *values,size_t count){auto result=env->NewLongArray(jsize(count));if(result)env->SetLongArrayRegion(result,0,jsize(count),values);return result;}
jlongArray array(JNIEnv *env,std::initializer_list<jlong> values){return array(env,values.begin(),values.size());}
MgmOfferResult offered(){MgmOfferResult result{};result.header=MGC_HEADER_INIT(MgmOfferResult);return result;}
jlongArray ids(JNIEnv *env,jlongArray output,MgcStatus status,const MgmOfferResult &result,jlong value,bool include_value,uint32_t max_ids){std::array<jlong,15> data{};size_t size=0;if(result.discarded_count>max_ids){data[size++]=MGC_INTERNAL_ERROR;if(include_value)data[size++]=0;data[size++]=0;}else{data[size++]=status;if(include_value)data[size++]=value;data[size++]=result.discarded_count;for(uint32_t i=0;i<result.discarded_count;++i)data[size++]=jlong(result.discarded_ids[i]);}env->SetLongArrayRegion(output,0,jsize(size),data.data());return output;}
}
#define JNI(name) Java_io_github_jichuo1_meguviz_media_MediaPlanner_##name
extern "C" JNIEXPORT jlongArray JNICALL JNI(nCreate)(JNIEnv *env,jclass,jint fps,jint window,jlong age,jlong delay,jlong max_lead,jlong min_lead,jlong tolerance,jlong uncertainty,jboolean phase){
    try{MgmPlannerConfig config{};config.header=MGC_HEADER_INIT(MgmPlannerConfig);config.target_fps=fps;config.frame_window=window;config.max_clock_age_ns=age;config.presentation_delay_ns=delay;config.max_lead_ns=max_lead;config.min_lead_ns=min_lead;config.original_tolerance_us=tolerance;config.max_clock_uncertainty_us=uncertainty;config.phase_lock=phase;
        auto planner=std::make_shared<Planner>();auto status=mgm_planner_create(&config,&planner->core);if(status)return array(env,{status,0});jlong handle=0;{std::lock_guard<std::mutex> lock(registry_mutex);if(planners.size()>=64||sequence==uint64_t(INT64_MAX))return array(env,{MGC_BACKPRESSURE,0});handle=jlong(++sequence);planners.emplace(handle,planner);}auto result=array(env,{MGC_SUCCESS,handle});if(!result){std::lock_guard<std::mutex> lock(registry_mutex);planners.erase(handle);}return result;
    }catch(...){return array(env,{MGC_OUT_OF_MEMORY,0});}
}
extern "C" JNIEXPORT jlongArray JNICALL JNI(nBegin)(JNIEnv *env,jclass,jlong handle,jlong media,jlong decoder,jlong surface,jlong format,jlong discontinuity,jint fps){
    auto p=acquire(handle);if(!p)return array(env,{MGC_INVALID_ARGUMENT,0,0});auto output=env->NewLongArray(15);if(!output)return nullptr;std::lock_guard<std::mutex> lock(p->mutex);auto result=offered();MgmEpoch epoch{uint64_t(media),uint64_t(decoder),uint64_t(surface),uint64_t(format),uint64_t(discontinuity)};uint64_t generation=0;auto status=mgm_planner_begin_target(p->core,&epoch,uint32_t(fps),&generation,&result);p->discard(result);return ids(env,output,status,result,jlong(generation),true,12);
}
extern "C" JNIEXPORT jlongArray JNICALL JNI(nCloseEpoch)(JNIEnv *env,jclass,jlong handle,jlong generation){auto p=acquire(handle);if(!p)return array(env,{MGC_INVALID_ARGUMENT,0});auto output=env->NewLongArray(14);if(!output)return nullptr;std::lock_guard<std::mutex> lock(p->mutex);auto result=offered();auto status=mgm_planner_close_epoch(p->core,uint64_t(generation),&result);p->discard(result);return ids(env,output,status,result,0,false,12);}
extern "C" JNIEXPORT jlongArray JNICALL JNI(nOffer)(JNIEnv *env,jclass,jlong handle,jlong generation,jlong frame,jlong pts){auto p=acquire(handle);if(!p)return array(env,{MGC_INVALID_ARGUMENT,0,0});auto output=env->NewLongArray(4);if(!output)return nullptr;try{std::lock_guard<std::mutex> lock(p->mutex);const uint64_t id=uint64_t(frame);bool inserted=p->frames.find(id)==p->frames.end();if(inserted)p->frames.emplace(id,pts);auto result=offered();auto status=mgm_planner_offer(p->core,uint64_t(generation),id,pts,&result);p->discard(result);if(inserted&&(status||!result.accepted))p->frames.erase(id);return ids(env,output,status,result,result.accepted,true,1);}catch(...){auto result=offered();return ids(env,output,MGC_OUT_OF_MEMORY,result,0,true,1);}}
extern "C" JNIEXPORT jlongArray JNICALL JNI(nClock)(JNIEnv *env,jclass,jlong handle,jlong generation,jboolean present,jlong media,jlong monotonic,jdouble speed,jboolean paused,jlong discontinuity,jlong uncertainty){auto p=acquire(handle);if(!p)return array(env,{MGC_INVALID_ARGUMENT,0,0});auto output=env->NewLongArray(15);if(!output)return nullptr;std::lock_guard<std::mutex> lock(p->mutex);MgmClockSnapshot clock{};clock.header=MGC_HEADER_INIT(MgmClockSnapshot);clock.media_us=media;clock.monotonic_ns=monotonic;clock.speed=speed;clock.paused=paused;clock.discontinuity=uint64_t(discontinuity);clock.uncertainty_us=uncertainty;auto result=offered();uint32_t state=0;auto status=mgm_planner_clock(p->core,uint64_t(generation),present?&clock:nullptr,&state,&result);p->discard(result);int java_state=5;if(status==MGC_CANCELLED){status=MGC_SUCCESS;java_state=3;}else if(!present)java_state=2;else if(state==MGM_CLOCK_READY)java_state=0;else if(state==MGM_CLOCK_PAUSED_STATE)java_state=1;else if(state==MGM_CLOCK_STALE_SNAPSHOT)java_state=4;return ids(env,output,status,result,java_state,true,12);}
extern "C" JNIEXPORT jlongArray JNICALL JNI(nPlan)(JNIEnv *env,jclass,jlong handle,jlong generation,jlong now){auto p=acquire(handle);if(!p)return array(env,{MGC_INVALID_ARGUMENT});auto output=env->NewLongArray(13);if(!output)return nullptr;std::lock_guard<std::mutex> lock(p->mutex);MgmProposal result{};result.header=MGC_HEADER_INIT(MgmProposal);auto status=mgm_planner_plan(p->core,uint64_t(generation),now,&result);jlong alpha=0;static_assert(sizeof(alpha)==sizeof(result.alpha),"binary64 Java transport");std::memcpy(&alpha,&result.alpha,sizeof(alpha));int64_t before=0,after=0;if(!status&&!result.waiting_reason){auto left=p->frames.find(result.before_id),right=p->frames.find(result.after_id);if(left==p->frames.end()||right==p->frames.end())status=MGC_INTERNAL_ERROR;else{before=left->second;after=right->second;}}const jlong data[]={status,result.waiting_reason,jlong(result.proposal_id),jlong(result.lease_generation),result.due_ns,result.media_us,jlong(result.before_id),before,jlong(result.after_id),after,alpha,result.uncertainty_us,result.mode};env->SetLongArrayRegion(output,0,13,data);return output;}
extern "C" JNIEXPORT jint JNICALL JNI(nCheck)(JNIEnv*,jclass,jlong handle,jlong token,jlong generation,jlong now,jboolean commit){auto p=acquire(handle);if(!p)return MGC_CANCELLED;std::lock_guard<std::mutex> lock(p->mutex);MgmProposal proposal{};proposal.header=MGC_HEADER_INIT(MgmProposal);proposal.proposal_id=uint64_t(token);proposal.lease_generation=uint64_t(generation);return commit?mgm_planner_commit(p->core,&proposal,now):mgm_planner_valid(p->core,&proposal,now);}
extern "C" JNIEXPORT jlongArray JNICALL JNI(nDelay)(JNIEnv *env,jclass,jlong handle,jdouble speed,jboolean clock){auto p=acquire(handle);if(!p)return array(env,{MGC_INVALID_ARGUMENT,0});std::lock_guard<std::mutex> lock(p->mutex);int64_t result=0;auto status=mgm_planner_effective_delay(p->core,speed,clock,&result);return array(env,{status,result});}
extern "C" JNIEXPORT jlongArray JNICALL JNI(nCounters)(JNIEnv *env,jclass,jlong handle){auto p=acquire(handle);if(!p)return array(env,{MGC_INVALID_ARGUMENT});std::lock_guard<std::mutex> lock(p->mutex);MgmPlannerCounters c{};c.header=MGC_HEADER_INIT(MgmPlannerCounters);auto status=mgm_planner_counters(p->core,&c);return array(env,{status,jlong(c.original),jlong(c.interpolate),jlong(c.snapped),jlong(c.no_future),jlong(c.no_previous),jlong(c.skipped_lead),jlong(c.skipped_behind)});}
extern "C" JNIEXPORT void JNICALL JNI(nRelease)(JNIEnv*,jclass,jlong handle){std::shared_ptr<Planner> removed;{std::lock_guard<std::mutex> lock(registry_mutex);auto i=planners.find(handle);if(i!=planners.end()){removed=std::move(i->second);planners.erase(i);}}}
