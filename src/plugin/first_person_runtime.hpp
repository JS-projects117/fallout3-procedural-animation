#pragma once
namespace fpa::first_person {
// No hook installation here: the caller owns the original NiNode pass and gate.
bool configure() noexcept;
bool target(void* node) noexcept;
void before(void* node) noexcept;
void after(void* node,bool gunMotion=false,double phase=0,double amplitude=0,double headBob=0) noexcept;
void setEnabled(bool enabled) noexcept;
}
