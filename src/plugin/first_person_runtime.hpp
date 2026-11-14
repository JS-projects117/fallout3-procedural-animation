#pragma once
namespace fpa::first_person {
// No hook installation here: the caller owns the original NiNode pass and gate.
bool configure() noexcept;
bool target(void* node) noexcept;
void before(void* node) noexcept;
void after(void* node) noexcept;
void setEnabled(bool enabled) noexcept;
}
