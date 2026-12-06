// Kismet offsets refer to the loaded script, after Unreal expands serialized pointers.
namespace costs {
 using Bytes = std::array<uint8_t, 5>;
 enum Mode : unsigned { Craft = 1, Materials = 2, Larva = 4, Quest = 8 };

 struct Site {
  unsigned modes;
  const char* owner;
  const char* function;
  int size, from, to;
  const char* original;
  uint8_t destination;
  int callOffset;
  const char* call;
 };

 constexpr Site StoryPayment(const char* owner) {
  return {Quest, owner, "MassReduceResourcesToFix", 0x3E6,
          0x349, 0x393, "19 00", 0x4D, 0x35F, "MassReduceCount"};
 }

 // CheckEnougthResourcesToStartFixing ends with "bIsEnougth = false; return". The 5-byte window
 // covers the tail of the out-property pointer plus EX_False, which becomes EX_True.
 constexpr int ReturnTrue = -2;
 constexpr Site StoryCheck(const char* owner, int size = 0x46C) {
  return {Quest, owner, "CheckEnougthResourcesToStartFixing", size,
          size - 8, ReturnTrue, "?? ?? ?? ?? 28 04 0B 53", 0, 0, nullptr};
 }

 constexpr Site sites[] = {
  {Craft | Materials, "BP_CraftController_C", "ReduceRecipeItems", 0x333,
   0x28E, 0x2E5, "19 01", 0x4D, 0x2A4, "MassReduceCount"},
  {Materials, "BP_ShipUpgradesTable_Controller_Simple_C", "ReduceRecipeItems", 0x38F,
   0x2EA, 0x341, "19 00", 0x4D, 0x300, "MassReduceCount"},
  {Materials, "GA_RepairToolPay_C", "ExecuteUbergraph_GA_RepairToolPay", 0x5D8,
   0x312, 0x35C, "19 00", 0x5F, 0x328, "MassReduceCount"},
  {Larva, "BP_Fuel_Beatle_C", "CanPay", 0x301,
   0x29E, -1, "28 06 FE 02 00", 0, 0, nullptr},
  {Larva, "GA_FuelBeatlePay_C", "ExecuteUbergraph_GA_FuelBeatlePay", 0x44F,
   0x196, 0x2FD, "0F", 0x0F, 0x2C0, "MassReduceCount"},
  StoryPayment("GA_BP_SecondHUB_FuelBeatle_Fix_C"),
  StoryPayment("GA_BoneRiff_Altar_TryFix_C"),
  StoryPayment("GA_Observatory_Electricity_TryFix_C"),
  StoryPayment("GA_RiverMouthBrokenGenerator_Run_Step1_RepairGenerator_C"),
  StoryPayment("GA_Sushilna_BrokenPump_TryFix_C"),
  StoryPayment("GA_DamagedWire_TryFix_C"),
  StoryPayment("GA_DryDockElectricBoard_TryFix_C"),
  StoryPayment("GA_EngineerAlcoStill_TryFix_C"),
  StoryPayment("GA_RiverMouthBrokenTrough_TryFix_C"),
  StoryPayment("GA_RadioTower_TryFix_C"),
  StoryPayment("GA_RadioTower_InspectInteraction_C"),
  StoryPayment("GA_GhoulTowerCamertone_Inspect_C"),
  {Quest, "GA_TryFixDamagedWire_C", "ExecuteUbergraph_GA_TryFixDamagedWire", 0x47F,
   0x202, 0x23A, "19 01", 0x19, 0x218, "ReduceItemCount"},
  {Quest, "GA_DoorUnlock_C", "ConsumeItem", 0x16B,
   0x11B, 0x153, "19 00", 0x06, 0x131, "ReduceItemCount"},
  StoryCheck("GA_BP_SecondHUB_FuelBeatle_Fix_C", 0x1F9),
  StoryCheck("GA_BoneRiff_Altar_TryFix_C"),
  StoryCheck("GA_Observatory_Electricity_TryFix_C"),
  StoryCheck("GA_RiverMouthBrokenGenerator_Run_Step1_RepairGenerator_C"),
  StoryCheck("GA_Sushilna_BrokenPump_TryFix_C"),
  StoryCheck("GA_DamagedWire_TryFix_C"),
  StoryCheck("GA_DryDockElectricBoard_TryFix_C"),
  StoryCheck("GA_EngineerAlcoStill_TryFix_C"),
  StoryCheck("GA_RiverMouthBrokenTrough_TryFix_C"),
  StoryCheck("GA_RadioTower_TryFix_C"),
  StoryCheck("GA_RadioTower_InspectInteraction_C"),
  StoryCheck("GA_GhoulTowerCamertone_Inspect_C"),
 };

 struct Patch {
  ObjectRef function;
  Addr script = 0;
  Bytes before{}, after{};
  bool active = false;
 };
 std::array<Patch, std::size(sites)> patches{};
 unsigned enabled = 0;
 unsigned failed = 0;
 ULONGLONG nextResolve = 0;

 Addr DeclaredFunction(Addr owner, const char* name) {
  if (!owner || ue::ObjName(ue::ObjClass(owner)) != "BlueprintGeneratedClass") return 0;
  int budget = 8192;
  for (Addr field = R<Addr>(owner + ue::L.StructChildren); field && budget--;
       field = R<Addr>(field + ue::L.FieldNext)) {
   if (ue::ObjName(field) == name && ue::Outer(field) == owner &&
       ue::ObjName(ue::ObjClass(field)) == "Function") return field;
  }
  return 0;
 }

 bool Resolve(const Site& site, Addr fn, Patch& result) {
  auto ref = Reference(fn);
  Array script{};
  if (!ref.address || !Rd(fn + ue::L.StructScript, script) || script.num != site.size ||
      script.capacity < script.num || !script.data || R<uint8_t>(script.data + script.num - 1) != 0x53)
   return false;
  auto at = script.data + site.from;
  Bytes previous{};
  if (!core::Match(at, site.original) || !Rd(at, previous)) return false;
  if (site.call && (R<uint8_t>(script.data + site.callOffset) != 0x1C ||
      ue::ObjName(R<Addr>(script.data + site.callOffset + 1)) != site.call)) return false;
  Bytes replacement = previous;
  if (site.to == ReturnTrue) {
   // EX_LetBool, EX_LocalOutVariable precede the pointer.
   if (R<uint8_t>(at - 6) != 0x14 || R<uint8_t>(at - 5) != 0x48) return false;
   replacement[4] = 0x27; // EX_True
  } else if (site.to < 0) replacement[0] = 0x27; // EX_True
  else {
   if (R<uint8_t>(script.data + site.to) != site.destination) return false;
   replacement[0] = 0x06; // EX_Jump, absolute offset within UStruct::Script
   uint32_t destination = site.to;
   memcpy(replacement.data() + 1, &destination, sizeof(destination));
  }
  result = {ref, script.data, previous, replacement, false};
  return true;
 }

 bool SameScript(const Site& site, const Patch& patch) {
  return patch.function.Live() && R<Addr>(patch.function.address + ue::L.StructScript) == patch.script &&
      R<int>(patch.function.address + ue::L.StructScript + sizeof(Addr)) == site.size;
 }

 void Restore(size_t i) {
  auto& patch = patches[i];
  auto& site = sites[i];
  Bytes current{};
  if (patch.active && SameScript(site, patch) &&
      Rd(patch.script + site.from, current) && current == patch.after)
   Wr(patch.script + site.from, patch.before);
  patch = {};
 }

 // No build gate: every site is checked on its own in Resolve (script size, original bytes,
 // callee name, jump target opcode). Game patches that leave a Blueprint intact keep it working.
 std::string Probe() { return ""; }

 // A changed site is skipped on its own. Only sites the mode cannot work without break the mode.
 constexpr size_t canPaySite = 3, paymentSite = 4;
 std::array<bool, std::size(sites)> skipped{};
 bool Required(size_t i) { return i == 0 || i == canPaySite || i == paymentSite; }

 // Passing the resource check without items is only safe once the same ability skips its deduction.
 bool PaymentActive(const Site& check) {
  for (size_t i = 0; i < std::size(sites); ++i)
   if (sites[i].to != ReturnTrue && !strcmp(sites[i].owner, check.owner)) return patches[i].active;
  return false;
 }

 Addr LoadFeedingAbility() {
  constexpr wchar_t path[] =
      L"/Game/Dreadmoor/Core/Features/FuelStation/GAS/GA_FuelBeatlePay.GA_FuelBeatlePay_C";
  Addr library = TypedDefault("Default__KismetSystemLibrary", "KismetSystemLibrary");
  ue::Call make(library, "MakeSoftClassPath");
  ue::Call convert(library, "Conv_SoftClassPathToSoftClassRef");
  ue::Call load(library, "LoadClassAsset_Blocking");
  auto softSize = [&] {
   for (auto& p : ue::Params(convert.fn))
    if (p.name == "ReturnValue") return p.size;
   return 0;
  }();
  if (softSize < 32 || softSize > 64 ||
      !Param(make, "PathString", "StrProperty", sizeof(Array)) ||
      !Param(make, "ReturnValue", "StructProperty", 32, "SoftClassPath") ||
      !Param(convert, "SoftClassPath", "StructProperty", 32, "SoftClassPath") ||
      !Param(convert, "ReturnValue", "SoftClassProperty", softSize) ||
      !Param(load, "AssetClass", "SoftClassProperty", softSize) ||
      !Param(load, "ReturnValue", "ClassProperty", 8)) return 0;

  constexpr int length = sizeof(path) / sizeof(wchar_t);
  // A top-level path has an empty SubPathString. The input FString borrows static text
  // for the call, and the two native results contain no heap-owned subpath buffer.
  const Array value{reinterpret_cast<Addr>(path), length, length};
  if (!make.Set("PathString", value).Go()) return 0;
  memcpy(convert.buf.data() + convert.At("SoftClassPath"),
         make.buf.data() + make.At("ReturnValue"), 32);
  if (!convert.Go()) return 0;
  memcpy(load.buf.data() + load.At("AssetClass"), convert.buf.data() + convert.At("ReturnValue"), softSize);
  if (!load.Go()) return 0;
  auto klass = load.Get<Addr>("ReturnValue");
  return ue::ObjName(klass) == "GA_FuelBeatlePay_C" ? klass : 0;
 }

 // Validate all loaded sites before applying a group. Classes can stream in as the player travels.
 void Tick() {
  auto now = GetTickCount64();
  if (now < nextResolve) return;
  nextResolve = now + 500;
  if (!LocalWorld().world || !RegistryReady()) {
   for (size_t i = 0; i < patches.size(); ++i) Restore(i);
   return;
  }
  std::array<uint64_t, std::size(sites)> names{};
  std::array<Addr, std::size(sites)> classes{};
  bool lookUpClasses = false;
  for (size_t i = 0; i < patches.size(); ++i) {
   auto& site = sites[i];
   if (!(site.modes & (enabled & ~failed))) { Restore(i); continue; }
   if (skipped[i]) continue;
   if (patches[i].active && !SameScript(site, patches[i])) Restore(i);
   if (patches[i].active && site.to == ReturnTrue && !PaymentActive(site)) Restore(i);
   if (patches[i].active) {
    Bytes actual{};
    if (!Rd(patches[i].script + site.from, actual) || actual != patches[i].after)
     failed |= site.modes & enabled;
   } else {
    names[i] = ue::Name(site.owner);
    lookUpClasses |= names[i] != 0;
   }
  }
  for (int n = lookUpClasses ? ue::ObjCount() - 1 : -1; n >= 0; --n) {
   Addr object = ue::ObjAt(n);
   if (!object) continue;
   auto name = R<uint64_t>(object + ue::L.ObjName);
   for (size_t i = 0; i < names.size(); ++i)
    if (names[i] && name == names[i] && ue::ObjName(ue::ObjClass(object)) == "BlueprintGeneratedClass")
     classes[i] = classes[i] ? 1 : object;
  }
  if ((classes[canPaySite] > 1 || patches[canPaySite].active) &&
      !classes[paymentSite] && !patches[paymentSite].active &&
      (enabled & Larva) && !(failed & Larva)) {
   classes[paymentSite] = LoadFeedingAbility();
   if (!classes[paymentSite]) failed |= Larva;
  }
  for (size_t i = 0; i < classes.size(); ++i) {
   if (!classes[i]) continue;
   if (Resolve(sites[i], DeclaredFunction(classes[i] > 1 ? classes[i] : 0, sites[i].function), patches[i]))
    continue;
   if (Required(i)) failed |= sites[i].modes & enabled;
   else skipped[i] = true;
  }
  for (size_t i = 0; i < patches.size(); ++i) {
   auto& site = sites[i];
   auto& patch = patches[i];
   if (!(site.modes & (enabled & ~failed))) { Restore(i); continue; }
   if (patch.active || !patch.script ||
       (i == canPaySite && !patches[paymentSite].script) ||
       (i == paymentSite && !patches[canPaySite].script) ||
       (site.to == ReturnTrue && !PaymentActive(site))) continue;
   if (Wr(patch.script + site.from, patch.after)) patch.active = true;
   else failed |= site.modes & enabled;
  }
  for (size_t i = 0; i < patches.size(); ++i)
   if (!(sites[i].modes & (enabled & ~failed))) Restore(i);
 }

 core::Feature Feature(const char* key, Mode mode) {
  return {
   [mode] { enabled |= mode; nextResolve = 0; },
   [mode] {
    enabled &= ~mode;
    failed &= ~mode;
    for (size_t i = 0; i < patches.size(); ++i)
     if (!(sites[i].modes & (enabled & ~failed))) { Restore(i); skipped[i] = false; }
   },
   [key, mode] {
    Tick();
    if (failed & mode) { core::Break(key, "SC_BYTES:ResourceBlueprints"); return; }
    if (mode == Larva && (!patches[canPaySite].active || !patches[paymentSite].active)) {
     core::Status(key, "waiting-for-feeding-ability"); return;
    }
    int changed = 0;
    bool active = false;
    for (size_t i = 0; i < patches.size(); ++i) {
     if (!(sites[i].modes & mode)) continue;
     changed += skipped[i];
     active |= patches[i].active;
    }
    if (active) { core::Status(key, changed ? "ready-partial" : "ready"); return; }
    core::Status(key, changed ? "waiting-for-blueprint-partial" : "waiting-for-blueprint");
   },
   Probe
  };
 }

 ue::Prop StructField(Addr structure, const char* name, const char* type, int size) {
  int total = R<int>(structure + ue::L.StructPropsSize);
  for (const auto& prop : ue::Props(structure))
   if (prop.name == name && prop.type == type && prop.size == size &&
       prop.off >= 0 && prop.off <= total - size) return prop;
  return {};
 }

 std::string CraftPinned(std::istringstream&) {
  auto ctx = LocalWorld();
  if (!(enabled & Craft)) return "err enable-free-craft";
  if (!ctx.world || !Reference(ctx.pawn).address || !WorldOwner(ctx.pawn, ctx.world) ||
      ue::ObjName(ue::ObjClass(ctx.pawn)) != "BP_CraftController_C" ||
      ObjectField(ctx.pawn, "Controller") != ctx.local ||
      !Reference(ObjectField(ctx.pawn, "PlayerInventory")).address) return "err open-workbench";

  nextResolve = 0;
  Tick();
  if ((failed & Craft) || !patches[0].active) return "err SC_BYTES:ReduceRecipeItems";
  ue::Call ready(ctx.pawn, "IsReadyForUse");
  if (!Param(ready, "bOut", "BoolProperty", 1) || !ready.Go() || !ready.Get<bool>("bOut"))
   return "err workbench-busy";

  auto systemName = ue::Name("DrdCraftingSubsystem");
  Addr system = 0;
  for (int n = ue::ObjCount() - 1; n >= 0; --n) {
   Addr object = ue::ObjAt(n);
   Addr klass = ue::ObjClass(object);
   auto name = R<uint64_t>(klass + ue::L.ObjName);
   if (systemName && name == systemName && ue::Outer(object) == ctx.world && Reference(object).address) {
    if (system) return "err SC_LAYOUT:DrdCraftingSubsystem";
    system = object;
   }
  }
  ue::Call pinned(system, "GetPinnedRecipe");
  if (!Param(pinned, "ReturnValue", "StructProperty", 8, "GameplayTag") || !pinned.Go())
   return "err SC_LAYOUT:GetPinnedRecipe";
  auto tag = pinned.Get<uint64_t>("ReturnValue");
  if (!tag) return "err pin-a-recipe";

  ue::Call craft(ctx.pawn, "CraftRecipe");
  int length = R<uint16_t>(craft.fn + 0xB6); // UFunction::ParmsSize
  if (length < 64 || length > 512) return "err SC_LAYOUT:CraftRecipe";
  if (!Param(craft, "Recipe", "StructProperty", length, "DrdCraftRecipe"))
   return "err SC_LAYOUT:CraftRecipe";
  auto parameters = ue::Params(craft.fn);
  constexpr uint64_t constReference = 0x2 | 0x80 | 0x8000000; // ConstParm, OutParm, ReferenceParm
  if (parameters.size() != 1 || parameters.front().off != 0 ||
      (R<uint64_t>(parameters.front().field + ue::L.PropFlags) & constReference) != constReference)
   return "err SC_LAYOUT:RecipeParam";

  ue::Call lookup(system, "GetRecipeByTag");
  if (!Param(lookup, "RecipeTag", "StructProperty", 8, "GameplayTag") ||
      !Param(lookup, "Recipe", "StructProperty", length, "DrdCraftRecipe") ||
      !Param(lookup, "ReturnValue", "BoolProperty", 1)) return "err SC_LAYOUT:GetRecipeByTag";
  auto fields = ue::Params(lookup.fn);
  auto out = std::find_if(fields.begin(), fields.end(), [](const auto& p) { return p.name == "Recipe"; });
  if (out == fields.end()) return "err SC_LAYOUT:RecipeResult";
  auto structure = R<Addr>(out->field + ue::L.PropSize);
  if (structure != R<Addr>(parameters.front().field + ue::L.PropSize) ||
      !(R<uint64_t>(out->field + ue::L.PropFlags) & 0x80) ||
      out->off + length > R<uint16_t>(lookup.fn + 0xB6)) return "err SC_LAYOUT:RecipeResult";
  auto recipeTag = StructField(structure, "RecipeTag", "StructProperty", 8);
  auto outputs = StructField(structure, "OutputItems", "ArrayProperty", sizeof(Array));
  // ProcessEvent calls this FProperty slot to destroy non-trivial values in this build.
  Addr destroy = R<Addr>(R<Addr>(out->field) + 0x138);
  if (!recipeTag.field || !outputs.field || destroy < gameCode.base ||
      destroy >= gameCode.base + gameCode.size) return "err SC_LAYOUT:RecipeDestroy";
  auto recipe = lookup.buf.data() + out->off;
  if (!lookup.Set("RecipeTag", tag).Go()) return "err SC_FAULT:GetRecipeByTag";
  struct RecipeResult {
   Addr field, destroy;
   void* value;
   ~RecipeResult() { reinterpret_cast<void (__fastcall*)(Addr, void*)>(destroy)(field, value); }
  } result{out->field, destroy, recipe};
  Array items{};
  if (!lookup.Get<bool>("ReturnValue") || R<uint64_t>(reinterpret_cast<Addr>(recipe) + recipeTag.off) != tag ||
      !Rd(reinterpret_cast<Addr>(recipe) + outputs.off, items) ||
      items.num != 1 || items.capacity < items.num || !items.data) return "err invalid-pinned-recipe";

  // The stock graph copies the const input into its persistent frame before starting the async load.
  return ue::CallRaw(ctx.pawn, craft.fn, recipe) ? "ok craft-started" : "err SC_FAULT:CraftRecipe";
 }
}
