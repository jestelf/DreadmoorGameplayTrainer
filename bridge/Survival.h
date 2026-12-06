// Game-specific features. Included in Game.cpp alongside the shared UE helpers.

Addr TypedDefault(const char* objectName, const char* className) {
 if (!RegistryReady()) return 0;
 Addr object = ue::FindByName(objectName);
 return object && ue::ObjName(ue::ObjClass(object)) == className ? object : 0;
}

struct God {
 bool owned = false;

 Addr Library() const {
  return TypedDefault("Default__DrdBlueprintFunctionsDebug", "DrdBlueprintFunctionsDebug");
 }

 std::string Probe() {
  Addr library = Library();
  if (!library) return "";
  return Param(ue::Call(library, "IsCheatInvulnerable"), "ReturnValue", "BoolProperty", 1) &&
      Param(ue::Call(library, "SetCheatInvulnerable"), "bInvulnerable", "BoolProperty", 1) ?
      "" : "SC_LAYOUT:CheatInvulnerable";
 }

 bool Read(bool& value) {
  ue::Call call(Library(), "IsCheatInvulnerable");
  if (!Param(call, "ReturnValue", "BoolProperty", 1) || !call.Go()) return false;
  value = call.Get<bool>("ReturnValue");
  return true;
 }

 bool Set(bool value) {
  ue::Call call(Library(), "SetCheatInvulnerable");
  return Param(call, "bInvulnerable", "BoolProperty", 1) &&
      call.Set("bInvulnerable", value).Go();
 }

 void Off() {
  if (owned) {
   bool value = false;
   if (Read(value) && value) Set(false);
  }
  owned = false;
 }

 void Tick() {
  if (!LocalWorld().world) { Off(); return; }
  bool enabled = false;
  if (!Read(enabled)) { core::Break("god", "SC_NAME:CheatInvulnerable"); return; }
  if (enabled) return;
  if (!Probe().empty() || !Set(true)) { core::Break("god", "SC_LAYOUT:CheatInvulnerable"); return; }
  owned = true;
  if (!Read(enabled) || !enabled) core::Break("god", "SC_LAYOUT:CheatInvulnerable");
 }
} god;

struct Attributes {
 int base = -1, current = -1;
};

bool AttributeLayout(Addr structure, int size, Attributes& layout) {
 if (ue::ObjName(structure) != "GameplayAttributeData") return false;
 layout = {};
 for (const auto& field : ue::Props(structure)) {
  if (field.type != "FloatProperty" || field.size != 4 || field.off < 0 || field.off > size - 4)
   continue;
  if (field.name == "BaseValue") layout.base = field.off;
  if (field.name == "CurrentValue") layout.current = field.off;
 }
 return layout.base >= 0 && layout.current == layout.base + 4;
}

Addr Attribute(Addr set, const char* name, Attributes& layout) {
 auto p = ue::FindProp(set, name);
 if (!p || p->type != "StructProperty" || p->size < 8 || p->size > 128 ||
     p->off <= 0 || p->off > 0x10000) return 0;
 return AttributeLayout(R<Addr>(p->field + ue::L.PropSize), p->size, layout) ? set + p->off : 0;
}

std::string ProbeAttributes(const char* className, const char* const* names, size_t count) {
 if (!RegistryReady()) return "";
 Addr cls = ue::FindByName(className);
 if (!cls) return "";
 auto fields = ue::Props(cls);
 for (size_t i = 0; i < count; ++i) {
  bool ok = false;
  for (const auto& field : fields) {
   if (field.name != names[i]) continue;
   Attributes layout{};
   ok = field.type == "StructProperty" && field.off > 0 &&
       AttributeLayout(R<Addr>(field.field + ue::L.PropSize), field.size, layout);
   break;
  }
  if (!ok) return std::string("SC_LAYOUT:") + names[i];
 }
 return "";
}

std::string ProbeStamina() {
 const char* names[]{"Stamina", "StaminaMax"};
 return ProbeAttributes("DrdAttributeSetPlayerCharacter", names, 2);
}

void RestoreStamina() {
 Context ctx = LocalWorld();
 auto actor = ctx.world ? FindCharacter(ctx) : ObjectRef{};
 if (!actor.address) return;
 Addr set = ObjectField(actor.address, "AttributeSetPlayerChar");
 if (!set || !Reference(set).address || ue::Outer(set) != actor.address ||
     ue::ObjName(ue::ObjClass(set)) != "DrdAttributeSetPlayerCharacter") {
  core::Break("stamina", "SC_NAME:AttributeSetPlayerChar");
  return;
 }
 Attributes staminaLayout, maxLayout;
 Addr stamina = Attribute(set, "Stamina", staminaLayout);
 Addr max = Attribute(set, "StaminaMax", maxLayout);
 if (!stamina || !max) { core::Break("stamina", "SC_LAYOUT:Stamina"); return; }
 struct Pair { float base, current; };
 Pair values{}, limits{};
 if (!Rd(stamina + staminaLayout.base, values) || !Rd(max + maxLayout.base, limits) ||
     !(limits.base > 0 && limits.base < 100000.f && limits.current > 0 && limits.current < 100000.f)) {
  core::Status("stamina", "waiting-for-stamina");
  return;
 }
 if (!std::isfinite(values.base) || !std::isfinite(values.current)) {
  core::Break("stamina", "SC_LAYOUT:Stamina");
  return;
 }
 if (values.base < limits.base || values.current < limits.current) {
  Pair filled{(std::max)(values.base, limits.base), (std::max)(values.current, limits.current)};
  if (!Wr(stamina + staminaLayout.base, filled)) core::Break("stamina", "SC_FAULT");
 }
}

struct BoatSpeed {
 static constexpr const char* fields[]{"MaxSpeed", "MaxBackwardSpeed",
                                       "AccelerationAtMinSpeed", "AccelerationAtMaxSpeed"};
 static constexpr float factors[]{2.f, 2.f, 1.6f, 1.6f};
 std::array<fish::Value, 4> backups{};
 std::array<Addr, 4> addresses{};
 ObjectRef boat, set;
 Addr world = 0;
 ULONGLONG nextSearch = 0;

 std::string Probe() { return ProbeAttributes("DrdAttributeSetShip", fields, std::size(fields)); }

 void Off() {
  if (boat.Live() && set.Live() && ObjectField(boat.address, "AttributeSetShip") == set.address) {
   for (size_t i = 0; i < backups.size(); ++i) {
    float value = 0;
    if (Rd(addresses[i], value) && backups[i].CanRestore(value))
     Wr(addresses[i], backups[i].original);
   }
  }
  backups = {};
  addresses = {};
  boat = set = {};
  nextSearch = 0;
 }

 ObjectRef FindBoat(Addr levelWorld) {
  if (boat.Live() && WorldOwner(boat.address, levelWorld)) return boat;
  ULONGLONG now = GetTickCount64();
  if (now < nextSearch) return {};
  nextSearch = now + 650;
  Addr cls = ue::FindByName("BP_SmallBoat_V2_C");
  if (!cls) return {};
  ObjectRef result{};
  int count = ue::ObjCount();
  if (count <= 0 || count > 1500000) return {};
  for (int i = count - 1; i >= 0; --i) {
   Addr candidate = ue::ObjAt(i);
   if (ue::ObjClass(candidate) != cls || !WorldOwner(candidate, levelWorld)) continue;
   auto ref = Reference(candidate);
   if (!ref.address) continue;
   if (result.address) return {};
   result = ref;
  }
  return result;
 }

 void Tick() {
  Context ctx = LocalWorld();
  if (world != ctx.world) { Off(); world = ctx.world; }
  if (!world) return;
  ObjectRef nextBoat = FindBoat(world);
  if (!nextBoat.address) return;
  ObjectRef nextSet = Reference(ObjectField(nextBoat.address, "AttributeSetShip"));
  if (!nextSet.address || ue::Outer(nextSet.address) != nextBoat.address ||
      ue::ObjName(ue::ObjClass(nextSet.address)) != "DrdAttributeSetShip") return;
  if (!Same(boat, nextBoat) || !Same(set, nextSet)) {
   Off();
   boat = nextBoat;
   set = nextSet;
   for (size_t i = 0; i < addresses.size(); ++i) {
    Attributes layout;
    Addr property = Attribute(set.address, fields[i], layout);
    if (!property) { core::Break("boatspeed", "SC_LAYOUT:ship-speed"); return; }
    addresses[i] = property + layout.current;
   }
  }
  auto changes = backups;
  std::array<float, 4> current{}, next{};
  for (size_t i = 0; i < addresses.size(); ++i) {
   if (!Rd(addresses[i], current[i]) || !changes[i].Apply(current[i], factors[i], next[i])) {
    core::Break("boatspeed", "SC_LAYOUT:ship-speed");
    return;
   }
  }
  for (size_t i = 0; i < addresses.size(); ++i) {
   if (current[i] != next[i] && !Wr(addresses[i], next[i])) {
    core::Break("boatspeed", "SC_FAULT");
    return;
   }
   changes[i].Commit(next[i]);
   backups[i] = changes[i];
  }
 }
} boatSpeed;

// Boat fuel and hull: top up GAS attributes to their maxima, resolved by property names.
bool Refill(Addr set, const char* valueName, const char* maxName) {
 Attributes valueLayout, maxLayout;
 Addr value = Attribute(set, valueName, valueLayout);
 Addr max = Attribute(set, maxName, maxLayout);
 if (!value || !max) return false;
 struct Pair { float base, current; };
 Pair values{}, limits{};
 if (!Rd(value + valueLayout.base, values) || !Rd(max + maxLayout.base, limits)) return false;
 if (!(limits.base > 0 && limits.base < 100000.f && limits.current > 0 && limits.current < 100000.f) ||
     !std::isfinite(values.base) || !std::isfinite(values.current)) return true; // not initialised yet
 if (values.base >= limits.base && values.current >= limits.current) return true;
 Pair filled{(std::max)(values.base, limits.base), (std::max)(values.current, limits.current)};
 return Wr(value + valueLayout.base, filled);
}

ObjectRef CurrentBoat(Context& ctx) {
 static ObjectRef cached;
 ctx = LocalWorld();
 if (!ctx.world) return cached = {};
 if (cached.Live() && WorldOwner(cached.address, ctx.world) && ue::IsA(cached.address, "BP_SmallBoat_V2_C"))
  return cached;
 // FindBoat is throttled; cache its result so fuel and hull share one search.
 ObjectRef found = boatSpeed.FindBoat(ctx.world);
 if (found.address) cached = found;
 return found;
}

std::string ProbeFuel() {
 const char* names[]{"Fuel", "FuelMax"};
 return ProbeAttributes("DrdAttributeSetShip", names, 2);
}

void RestoreFuel() {
 Context ctx;
 ObjectRef boat = CurrentBoat(ctx);
 if (!boat.address) { core::Status("fuel", "waiting-for-boat"); return; }
 Addr set = ObjectField(boat.address, "AttributeSetShip");
 if (!set || !Reference(set).address || ue::Outer(set) != boat.address ||
     ue::ObjName(ue::ObjClass(set)) != "DrdAttributeSetShip") {
  core::Break("fuel", "SC_NAME:AttributeSetShip");
  return;
 }
 if (!Refill(set, "Fuel", "FuelMax")) { core::Break("fuel", "SC_LAYOUT:Fuel"); return; }
 core::Status("fuel", "full-tank");
}

std::string ProbeHull() {
 const char* names[]{"Health", "MaxHealth"};
 return ProbeAttributes("DrdAttributeSetHealth", names, 2);
}

void RestoreHull() {
 Context ctx;
 ObjectRef boat = CurrentBoat(ctx);
 if (!boat.address) { core::Status("hull", "waiting-for-boat"); return; }
 auto prop = ue::FindProp(boat.address, "Sectors");
 if (!prop || prop->type != "MapProperty" || prop->off <= 0 || prop->off > 0x10000) {
  core::Break("hull", "SC_LAYOUT:Sectors");
  return;
 }
 // TMap<uint8, DrdShipSector*>: sparse array of {key, pad, value, HashNextId, HashIndex}, 24 bytes.
 Array entries{};
 if (!Rd(boat.address + prop->off, entries) || entries.num < 0 || entries.num > 64 ||
     entries.capacity < entries.num || (entries.num && !entries.data)) {
  core::Break("hull", "SC_LAYOUT:Sectors");
  return;
 }
 int repaired = 0;
 for (int i = 0; i < entries.num; ++i) {
  Addr sector = R<Addr>(entries.data + 24ull * i + 8);
  if (!sector || !Reference(sector).address || !ue::IsA(sector, "DrdShipSector") ||
      !WorldOwner(sector, ctx.world)) continue; // free slot of the sparse array
  Addr set = ObjectField(sector, "AttributeSetHealth");
  if (!set || !Reference(set).address || ue::ObjName(ue::ObjClass(set)) != "DrdAttributeSetHealth") continue;
  if (!Refill(set, "Health", "MaxHealth")) { core::Break("hull", "SC_LAYOUT:Health"); return; }
  ++repaired;
 }
 if (!repaired) { core::Status("hull", "waiting-for-sectors"); return; }
 core::Status("hull", "sectors:" + std::to_string(repaired));
}
