#pragma once
namespace fpa::player_view {
bool configure() noexcept;
bool bodyEnabled() noexcept;
bool target(void*) noexcept;
void before(void*) noexcept;
void after(void*) noexcept;
void setEnabled(bool) noexcept;
}
