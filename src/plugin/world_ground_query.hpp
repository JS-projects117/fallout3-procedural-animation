#pragma once
#include <cstdint>
namespace fpa::world_ground_query {
enum class Status { hit,miss,busy,unavailable };
struct Hit { float point[3]{}; float normal[3]{}; unsigned layer{}; std::uintptr_t supportId{}; };
// Signature validation only; installs no hooks and changes no world state.
bool configure() noexcept;
// Cell is the current actor's parent cell. Coordinates use native game XYZ.
// Returns false for unavailable/busy worlds or no static hit. Native faults
// propagate after releasing our world lock; no engine pointer is retained.
bool cast(void* cell,const float* start,const float* end,Hit& result,Status* status=nullptr);
}
