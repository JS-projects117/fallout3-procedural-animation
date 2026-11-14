#pragma once
#include <cstdint>

namespace fpa::binding {
// Borrowed identities valid only during the current scene update. Never retain
// and dereference these pointers on a later frame without resolving again.
struct Owner {
    void* actor{};
    void* loadedRoot{};
    void* cell{};
    void* process{};
    std::uint32_t formId{};
    std::uint32_t lifeState{};
    bool isPlayer{};
};

// Supported executable only. Resolves a current third-person humanoid scene
// object through native scene ownership, without enumerating world references.
// Dead/unprocessed owners may still resolve so callers can restore their last
// corrections before bypassing animation; require lifeState==0 and process for
// new animation work. Skeleton shape/action eligibility remain caller checks.
bool findOwner(void* sceneObject,Owner& result) noexcept;
}
