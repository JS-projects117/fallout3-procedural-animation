#pragma once
namespace fpa {
#ifdef FPA_DISTRIBUTION
inline constexpr bool developmentCapture = false;
#else
inline constexpr bool developmentCapture = true;
#endif
}
