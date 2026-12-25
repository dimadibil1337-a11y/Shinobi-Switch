#include "gpu35_cache.h"
#include <array>
#include <atomic>
#include <mutex>
#include <algorithm>
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif
namespace vu35 {
namespace {struct Slot{bool valid=false;uint64_t hash=0,stamp=0;Job key{};Result result{};};std::mutex mu; std::array<Slot,CACHE_SIZE> cache;std::array<Job,MAX_BATCH> pending;std::array<uint64_t,MAX_BATCH> hashes;std::array<uint16_t,CACHE_SIZE> pendingIndex{};uint32_t count=0;uint64_t age=0;std::atomic<bool> enabled{false};std::atomic<uint64_t> offers{},queued{},dropped{},batches{},valid{},rejected{},hit{},miss{},stages{};
uint64_t hash(const Job& j){
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
 uint64_t words[10];memcpy(words,&j,sizeof(j));uint32_t a=0x9e3779b9u,b=0x85ebca6bu;for(unsigned i=0;i<10;i+=2){a=__crc32cd(a,words[i]);b=__crc32cd(b,words[i+1]);}return (uint64_t(b)<<32)|(a^((b<<13)|(b>>19)));
#else
 uint32_t words[20];memcpy(words,&j,sizeof(j));uint64_t h=0xcbf29ce484222325ull;for(uint32_t v:words){h^=v;h*=1099511628211ull;}return h^(h>>32);
#endif
}
bool equal(const Job&a,const Job&b){return memcmp(&a,&b,sizeof(a))==0;}
Slot* find(const Job&j,uint64_t h){auto base=(h&(CACHE_SETS-1))*CACHE_WAYS;for(uint32_t w=0;w<CACHE_WAYS;++w){auto&slot=cache[base+w];if(slot.valid&&slot.hash==h&&equal(slot.key,j))return &slot;}return nullptr;}
bool present(const Job&j,uint64_t h){return find(j,h)!=nullptr;}}
void enable(bool v) noexcept{std::lock_guard<std::mutex> l(mu);enabled.store(false,std::memory_order_release);count=0;age=0;pendingIndex.fill(0);for(auto& x:cache)x.valid=false;offers=queued=dropped=batches=valid=rejected=hit=miss=stages=0;enabled.store(v,std::memory_order_release);}
bool active() noexcept{return enabled.load(std::memory_order_acquire);}
void offer(const float matrix[4][4],const uint8_t* mem,uint32_t top) noexcept{if(!active()||!mem)return;std::unique_lock<std::mutex> lock(mu,std::try_to_lock);if(!lock||!active()){++dropped;return;}++offers;if(count>=MAX_BATCH)return;Job j{};memcpy(j.col,matrix,64);j.vertex[3]=0x3f800000u;for(uint32_t phase=0;phase<2;++phase)for(uint32_t i=0;i<26;++i){uint32_t addr=((top+6+phase+i*3u)&1023u)*16u;memcpy(j.vertex,mem+addr,12);uint64_t h=hash(j);if(present(j,h))continue;uint16_t ix=pendingIndex[h&(CACHE_SIZE-1)];if(ix&&ix<=count&&hashes[ix-1]==h&&equal(pending[ix-1],j))continue;if(count==MAX_BATCH){++dropped;return;}pending[count]=j;hashes[count]=h;pendingIndex[h&(CACHE_SIZE-1)]=uint16_t(++count);++queued;}}
bool lookup(const Job&j,Result&out) noexcept{if(!active())return false;std::unique_lock<std::mutex> lock(mu,std::try_to_lock);if(!lock||!active()){++miss;return false;}uint64_t h=hash(j);auto*slot=find(j,h);if(!slot){++miss;return false;}slot->stamp=++age;out=slot->result;++hit;return true;}
uint32_t take(Job*dst,uint32_t max) noexcept{if(!active())return 0;std::unique_lock<std::mutex> lock(mu,std::try_to_lock);if(!lock||!active())return 0;uint32_t n=std::min(max,count);if(n){memcpy(dst,pending.data(),n*sizeof(Job));count-=n;if(count){memmove(pending.data(),pending.data()+n,count*sizeof(Job));memmove(hashes.data(),hashes.data()+n,count*sizeof(uint64_t));}pendingIndex.fill(0);for(uint32_t k=0;k<count;++k)pendingIndex[hashes[k]&(CACHE_SIZE-1)]=uint16_t(k+1);++batches;}return n;}
void publish(const Job*j,const Result*r,uint32_t n) noexcept{if(!active())return;std::lock_guard<std::mutex> lock(mu);if(!active())return;for(uint32_t i=0;i<n;++i){if(r[i].meta[0]!=1){++rejected;continue;}uint64_t h=hash(j[i]);auto*slot=find(j[i],h);if(!slot){auto base=(h&(CACHE_SETS-1))*CACHE_WAYS;slot=&cache[base];for(uint32_t w=0;w<CACHE_WAYS;++w){auto&other=cache[base+w];if(!other.valid){slot=&other;break;}if(other.stamp<slot->stamp)slot=&other;}}slot->key=j[i];slot->result=r[i];slot->hash=h;slot->stamp=++age;slot->valid=true;++valid;}}
void stageHits(uint32_t n) noexcept{stages.fetch_add(n,std::memory_order_relaxed);}
void stageHit() noexcept{stageHits(1);}
Stats stats() noexcept{return {offers.load(),queued.load(),dropped.load(),batches.load(),valid.load(),rejected.load(),hit.load(),miss.load(),stages.load()};}
}
