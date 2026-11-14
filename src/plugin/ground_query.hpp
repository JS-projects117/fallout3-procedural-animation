#pragma once

namespace fpa::ground_query {
// Supported executable only. Installs a callsite-local adapter for the native
// camera query's contact iteration; does not alter any collision filter masks.
bool install() noexcept;

// Same ABI inputs/outputs as native 0x568BE0. Only this thread and this call use
// static support filtering. End is updated to the selected point; contact is a
// caller-owned 0x40-byte native result. Returns false when not installed.
// Native exceptions propagate: this wrapper never swallows a physics exception.
bool cast(void* context,float* start,float* end,void* contact);
}
