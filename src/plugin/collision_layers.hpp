#pragma once
namespace fpa::runtime {
// Fallout3Layer in niftools/nifxml: static=1, terrain=13, ground=17.
// Do not conflate terrain meshes with the engine's separate ground layer.
constexpr bool staticSupportLayer(unsigned layer) {
    return layer==1||layer==13||layer==17;
}
}
