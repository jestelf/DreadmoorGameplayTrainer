#pragma once
#include <cmath>

namespace fish {
 enum class Mode { Reel, Fight, NoRegen };

 struct Field {
  const char* name;
  float factor;
 };
 inline constexpr Field Reel[] = {
  {"PullSpeed", 3.f}, {"PullSpeedExhausted", 3.f}, {"TensionPerSec", .35f}
 };
 inline constexpr Field Fight[] = {
  {"StaminaDrainPerSec", 3.f}, {"MoveSpeed", .5f}
 };
 inline constexpr Field NoRegen[] = {
  {"StaminaRegenPerSec", 0.f}, {"FailedQTEStaminaRegenPerSec", 0.f}
 };

 struct Value {
  float original = 0;
  float applied = 0;
  bool owned = false;

  bool Apply(float current, float factor, float& next) {
   if (!std::isfinite(current) || current < 0 || current > 100000.f) return false;
   if (!owned || current != applied) original = current;
   next = original * factor;
   if (!std::isfinite(next) || next > 100000.f) return false;
   return true;
  }
  void Commit(float next) { applied = next; owned = true; }
  bool CanRestore(float current) const { return owned && current == applied; }
 };
}
