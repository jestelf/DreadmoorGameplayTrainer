// Item grant: stock TryAddNewItemByDataAsset on the player controller's BP_InventoryComponent,
// with the item chosen through the recipe pinned in the crafting book (CostItems or OutputItems).
namespace items {
 constexpr uint64_t OutParm = 0x100, ReferenceParm = 0x8000000;
 float amount = 1.f; // multiplier from the trainer's step parameter

 uint64_t Flags(Addr field) { return R<uint64_t>(field + ue::L.PropFlags); }

 // FProperty::DestroyValue slot in this engine build (also used by CraftPinned).
 bool Destroy(Addr field, void* value) {
  Addr destroy = R<Addr>(R<Addr>(field) + 0x138);
  if (destroy < gameCode.base || destroy >= gameCode.base + gameCode.size) return false;
  reinterpret_cast<void (__fastcall*)(Addr, void*)>(destroy)(field, value);
  return true;
 }

 Addr Inventory(const Context& ctx) {
  Addr inventory = ObjectField(ctx.local, "BP_InventoryComponent");
  return inventory && Reference(inventory).address && ue::Outer(inventory) == ctx.local ? inventory : 0;
 }

 // Calls TryAddNewItemByDataAsset(Item, Count, Component, true, false, out Result, out NewItem,
 // out StackDelta, -1, -1) exactly as WBP_CheatPanel does. Inputs are matched by order and type.
 std::string Add(Addr inventory, Addr asset, int count) {
  ue::Call call(inventory, "TryAddNewItemByDataAsset");
  if (!call.fn) return "SC_NAME:TryAddNewItemByDataAsset";
  auto params = ue::Params(call.fn);
  int objects = 0, ints = 0, bools = 0;
  for (const auto& p : params) {
   uint64_t flags = Flags(p.field);
   if (p.off < 0 || p.off + p.size > static_cast<int>(call.buf.size())) return "SC_LAYOUT:TryAddNewItem";
   if ((flags & OutParm) && !(flags & ReferenceParm)) continue; // pure output
   auto at = call.buf.data() + p.off;
   if ((p.type == "ObjectProperty" || p.type == "ObjectPtrProperty") && p.size == 8) {
    Addr value = objects++ == 0 ? asset : inventory;
    memcpy(at, &value, 8);
   } else if (p.type == "IntProperty" && p.size == 4) {
    int value = ints++ == 0 ? count : -1;
    memcpy(at, &value, 4);
   } else if (p.type == "BoolProperty") {
    *at = bools++ == 0 ? 1 : 0;
   } else return "SC_LAYOUT:TryAddNewItem:" + p.name;
  }
  if (objects != 2 || ints != 3 || bools != 2) return "SC_LAYOUT:TryAddNewItem";
  bool ok = call.Go();
  // Outputs such as NewItem (S_InventoryItem) own strings and arrays.
  for (const auto& p : params) {
   uint64_t flags = Flags(p.field);
   if ((flags & OutParm) && !(flags & ReferenceParm) &&
       (p.type == "StructProperty" || p.type == "ArrayProperty" || p.type == "StrProperty"))
    Destroy(p.field, call.buf.data() + p.off);
  }
  return ok ? "" : "SC_FAULT:TryAddNewItem";
 }

 // Resolves an item reference stored in a recipe entry: hard pointer or TSoftObjectPtr.
 Addr LoadItem(Addr at, const ue::Prop& field) {
  if (field.type == "ObjectProperty" || field.type == "ObjectPtrProperty") return R<Addr>(at);
  if (field.type != "SoftObjectProperty" || field.size < 32 || field.size > 64) return 0;
  Addr library = TypedDefault("Default__KismetSystemLibrary", "KismetSystemLibrary");
  ue::Call load(library, "LoadAsset_Blocking");
  if (!Param(load, "Asset", "SoftObjectProperty", field.size) ||
      !Param(load, "ReturnValue", "ObjectProperty", 8)) return 0;
  // Borrowed shallow copy: native params are not destroyed by ProcessEvent.
  memcpy(load.buf.data() + load.At("Asset"), reinterpret_cast<void*>(at), field.size);
  return load.Go() ? load.Get<Addr>("ReturnValue") : 0;
 }

 struct Entry { Addr asset; int count; };

 // TArray<struct{item, count}> inside the recipe: element layout by reflection.
 bool Entries(Addr recipe, const ue::Prop& array, std::vector<Entry>& out, std::string& error) {
  Addr inner = R<Addr>(array.field + ue::L.PropSize);
  auto info = ue::PropInfo(inner);
  if (info.type != "StructProperty") { error = "SC_LAYOUT:RecipeItems"; return false; }
  Addr element = R<Addr>(inner + ue::L.PropSize);
  int stride = R<int>(element + ue::L.StructPropsSize);
  ue::Prop item{}, amountField{};
  for (const auto& p : ue::Props(element)) {
   bool object = p.type == "ObjectProperty" || p.type == "ObjectPtrProperty" || p.type == "SoftObjectProperty";
   if (object && !item.field) item = p;
   if (p.type == "IntProperty" && p.size == 4 && !amountField.field) amountField = p;
  }
  Array values{};
  if (stride <= 0 || stride > 0x400 || !item.field || !Rd(recipe + array.off, values) ||
      values.num < 0 || values.num > 32 || values.capacity < values.num || (values.num && !values.data)) {
   error = "SC_LAYOUT:RecipeItems";
   return false;
  }
  for (int i = 0; i < values.num; ++i) {
   Addr base = values.data + static_cast<Addr>(stride) * i;
   Addr asset = LoadItem(base + item.off, item);
   int count = amountField.field ? R<int>(base + amountField.off) : 1;
   if (!asset || !Reference(asset).address || !ue::IsA(asset, "DataAsset")) { error = "err item-not-loaded"; return false; }
   out.push_back({asset, count > 0 && count < 10000 ? count : 1});
  }
  return true;
 }

 std::string GivePinned(bool ingredients) {
  Context ctx = LocalWorld();
  if (!ctx.world) return "err load-a-save";
  Addr inventory = Inventory(ctx);
  if (!inventory) return "err SC_NAME:BP_InventoryComponent";

  auto systemName = ue::Name("DrdCraftingSubsystem");
  Addr system = 0;
  for (int n = ue::ObjCount() - 1; n >= 0; --n) {
   Addr object = ue::ObjAt(n);
   if (!object || ue::Outer(object) != ctx.world) continue;
   if (systemName && R<uint64_t>(ue::ObjClass(object) + ue::L.ObjName) == systemName && Reference(object).address) {
    if (system) return "err SC_LAYOUT:DrdCraftingSubsystem";
    system = object;
   }
  }
  ue::Call pinned(system, "GetPinnedRecipe");
  if (!Param(pinned, "ReturnValue", "StructProperty", 8, "GameplayTag") || !pinned.Go())
   return "err SC_LAYOUT:GetPinnedRecipe";
  auto tag = pinned.Get<uint64_t>("ReturnValue");
  if (!tag) return "err pin-a-recipe";

  ue::Call lookup(system, "GetRecipeByTag");
  auto fields = ue::Params(lookup.fn);
  auto out = std::find_if(fields.begin(), fields.end(), [](const auto& p) { return p.name == "Recipe"; });
  if (!Param(lookup, "RecipeTag", "StructProperty", 8, "GameplayTag") || !Param(lookup, "ReturnValue", "BoolProperty", 1) ||
      out == fields.end() || out->type != "StructProperty" ||
      ue::ObjName(R<Addr>(out->field + ue::L.PropSize)) != "DrdCraftRecipe")
   return "err SC_LAYOUT:GetRecipeByTag";
  Addr structure = R<Addr>(out->field + ue::L.PropSize);
  ue::Prop list{};
  for (const auto& p : ue::Props(structure))
   if (p.name == (ingredients ? "CostItems" : "OutputItems") && p.type == "ArrayProperty") list = p;
  if (!list.field) return "err SC_LAYOUT:DrdCraftRecipe";
  if (!lookup.Set("RecipeTag", tag).Go()) return "err SC_FAULT:GetRecipeByTag";
  Addr recipe = reinterpret_cast<Addr>(lookup.buf.data() + out->off);
  struct Guard {
   Addr field; void* value;
   ~Guard() { Destroy(field, value); }
  } guard{out->field, reinterpret_cast<void*>(recipe)};
  if (!lookup.Get<bool>("ReturnValue")) return "err invalid-pinned-recipe";

  std::vector<Entry> entries;
  std::string error;
  if (!Entries(recipe, list, entries, error)) return error.rfind("err ", 0) == 0 ? error : "err " + error;
  if (entries.empty()) return "err recipe-has-no-items";
  int multiplier = static_cast<int>(amount);
  if (multiplier < 1 || multiplier > 1000) multiplier = 1;
  for (const auto& entry : entries) {
   auto result = Add(inventory, entry.asset, entry.count * multiplier);
   if (!result.empty()) return "err " + result;
  }
  return "ok items-added:" + std::to_string(entries.size());
 }

 std::string Ingredients(std::istringstream&) { return GivePinned(true); }
 std::string Output(std::istringstream&) { return GivePinned(false); }
}
