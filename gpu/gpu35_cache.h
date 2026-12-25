#pragma once
#include <cstdint>
#include <cstring>
namespace vu35 {
constexpr uint32_t MAX_BATCH=512,CACHE_SETS=4096,CACHE_WAYS=4,CACHE_SIZE=CACHE_SETS*CACHE_WAYS;
struct alignas(16) Job{uint32_t col[4][4];uint32_t vertex[4];};
struct alignas(16) Stage{uint32_t value[4];uint32_t sign[4];uint32_t minimum[4];};
struct alignas(16) Result{Stage stage[4];uint32_t meta[4];};
static_assert(sizeof(Job)==80&&sizeof(Stage)==48&&sizeof(Result)==208);
void enable(bool) noexcept;
bool active() noexcept;
void offer(const float matrix[4][4],const uint8_t* mem,uint32_t top) noexcept;
bool lookup(const Job&,Result&) noexcept;
uint32_t take(Job*,uint32_t max) noexcept;
void publish(const Job*,const Result*,uint32_t) noexcept;
struct Stats{uint64_t offers,queued,dropped,batches,valid,rejected,hit,miss,stages;};
void stageHit() noexcept;
void stageHits(uint32_t n) noexcept;
Stats stats() noexcept;
}
