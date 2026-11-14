#pragma once

namespace fpa::ground_query::detail {
// Internal seams shared by the native adapter and its isolated tests. Callbacks
// let the tests exercise real filtering/scope code without engine addresses.
using Lookup=void*(__cdecl*)(void*);
using Cast=bool(__cdecl*)(void*,float*,float*,void*);
// Preflight only; callers guard inaccessible pointers outside physics locks.
bool attachedWorld(const void* context);
void* filteredLookup(void* collidable,unsigned scope,Lookup original);
bool scopedCast(unsigned& scope,Cast query,void* context,float* start,float* end,void* contact);
}
