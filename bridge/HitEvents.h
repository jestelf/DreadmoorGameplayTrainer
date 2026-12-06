// Local-player filter for the game's damage gameplay event.
using GameplayEvent = int (__fastcall*)(Addr, uint64_t, const void*);

struct HitEvents {
 std::atomic<GameplayEvent> original{nullptr};
 Addr slot = 0;
 Addr world = 0;
 int offset = 0;
 uint64_t damageTag = 0;
 uint64_t blockTag = 0;
 bool noHit = false, heldBlock = false, oneHit = false;
 int eventInstigator = -1, eventOptional = -1;
 int boosted = 0;
 ObjectRef actor, asc;

 static int __fastcall Dispatch(Addr component, uint64_t tag, const void* payload);

 std::string Probe() {
  auto call = core::ScanUnique({
   "48 8B 00 4D 8B C6 48 8B 54 24 30 48 8B CB FF 90 ?? ?? ?? ?? E9 ?? ?? ?? ?? 80 3D"
  }, gameCode);
  int displacement = 0;
  if (!call || !Rd(call + 16, displacement) || displacement <= 0 ||
      displacement > 0x1000 || displacement % sizeof(Addr)) return "SC_SIG:HandleGameplayEvent";
  offset = displacement;
  return "";
 }

 static bool Swap(Addr address, Addr expected, Addr value) {
  DWORD protection = 0;
  auto entry = reinterpret_cast<void**>(address);
  if (!VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &protection)) return false;
  auto before = InterlockedCompareExchangePointer(entry, reinterpret_cast<void*>(value),
                                                   reinterpret_cast<void*>(expected));
  DWORD unused;
  VirtualProtect(entry, sizeof(*entry), protection, &unused);
  return reinterpret_cast<Addr>(before) == expected;
 }

 void Release() {
  asc = actor = {};
  world = 0;
  if (slot) Swap(slot, reinterpret_cast<Addr>(&Dispatch), reinterpret_cast<Addr>(original.load()));
  slot = 0;
 }

 enum Mode { NoHit, Block, OneHit };

 void SetMode(Mode mode, bool enabled) {
  if (mode == Block) heldBlock = enabled;
  else if (mode == OneHit) oneHit = enabled;
  else noHit = enabled;
  if (!heldBlock && !noHit && !oneHit) Release();
 }

 // FGameplayEventData member offsets, resolved by reflection.
 bool EventLayout() {
  if (eventInstigator >= 0 && eventOptional >= 0) return true;
  Addr structure = ue::FindByName("GameplayEventData");
  if (!structure || ue::ObjName(ue::ObjClass(structure)) != "ScriptStruct") return false;
  for (const auto& p : ue::Props(structure)) {
   bool object = (p.type == "ObjectProperty" || p.type == "ObjectPtrProperty") && p.size == 8;
   if (object && p.name == "Instigator") eventInstigator = p.off;
   if (object && p.name == "OptionalObject") eventOptional = p.off;
  }
  return eventInstigator >= 0 && eventOptional >= 0;
 }

 // The attacker is the player, or an actor owned by the player (weapon, projectile).
 bool FromPlayer(Addr instigator) {
  for (int depth = 0; instigator && depth < 4; ++depth) {
   if (instigator == actor.address) return true;
   instigator = ObjectField(instigator, "Owner");
  }
  return false;
 }

 // DrdApplyDamage passes BP_DamageData as OptionalObject with a double Damage field.
 void Boost(const void* payload) {
  if (!payload || eventInstigator < 0 || eventOptional < 0) return;
  auto base = reinterpret_cast<Addr>(payload);
  if (!FromPlayer(R<Addr>(base + eventInstigator))) return;
  Addr data = R<Addr>(base + eventOptional);
  if (!data || !Reference(data).address || !ue::IsA(data, "BP_DamageData_C")) return;
  auto p = ue::FindProp(data, "Damage");
  if (!p || p->type != "DoubleProperty" || p->size != 8 || p->off <= 0 || p->off > 0x1000) return;
  double damage = 0;
  if (!Rd(data + p->off, damage) || !(damage > 0) || damage >= 99999.0) return;
  if (Wr(data + p->off, 99999.0)) ++boosted;
 }

 void Tick(const char* key) {
  Context ctx = LocalWorld();
  if (!ctx.world) { Release(); return; }
  ObjectRef player = ctx.pawn && WorldOwner(ctx.pawn, ctx.world) && ue::IsA(ctx.pawn, "DrdDiverCharacter") ?
      Reference(ctx.pawn) : FindCharacter(ctx);
  if (!player.address) { Release(); return; }
  if (!strcmp(key, "onehit")) {
   if (!EventLayout()) { core::Break(key, "SC_LAYOUT:GameplayEventData"); return; }
   core::Status(key, boosted ? "hits:" + std::to_string(boosted) : "waiting-for-hit");
  }
  if (!strcmp(key, "perfectblock") && !blockTag) {
   blockTag = ue::Name("Ability.Block");
   if (!blockTag) { core::Break(key, "SC_NAME:Ability.Block"); return; }
  }
  if (Same(player, actor) && asc.Live() && world == ctx.world &&
      R<Addr>(slot) == reinterpret_cast<Addr>(&Dispatch)) return;
  Release();
  if (!offset && !Probe().empty()) { core::Break(key, "SC_SIG:HandleGameplayEvent"); return; }
  Addr component = GetASC(player.address);
  ObjectRef target = Reference(component);
  if (!target.address) return;

  damageTag = ue::Name("GAS.Event.Damage");
  blockTag = ue::Name("Ability.Block");
  Addr base = TypedDefault("Default__AbilitySystemComponent", "AbilitySystemComponent");
  if (!damageTag || !base) { core::Break(key, "SC_NAME:DamageEvent"); return; }
  Addr targetSlot = R<Addr>(component) + offset;
  Addr expected = R<Addr>(R<Addr>(base) + offset);
  if (expected < gameCode.base || expected >= gameCode.base + gameCode.size ||
      R<Addr>(targetSlot) != expected) { core::Break(key, "SC_LAYOUT:DamageEventSlot"); return; }
  original.store(reinterpret_cast<GameplayEvent>(expected));
  if (!Swap(targetSlot, expected, reinterpret_cast<Addr>(&Dispatch))) {
   core::Break(key, "SC_FAULT");
   return;
  }
  slot = targetSlot;
  actor = player;
  asc = target;
  world = ctx.world;
 }

 core::Feature Definition(const char* key, Mode mode) {
  return {[this, mode] { SetMode(mode, true); },
          [this, mode] { SetMode(mode, false); },
          [this, key] { Tick(key); }, [this] { return Probe(); }};
 }
} hitEvents;

int __fastcall HitEvents::Dispatch(Addr component, uint64_t tag, const void* payload) {
 // All actors share the base AbilitySystemComponent vtable, so enemy damage events pass here too.
 if (hitEvents.oneHit && GetCurrentThreadId() == ue::gGameThread && tag == hitEvents.damageTag &&
     component != hitEvents.asc.address && hitEvents.asc.Live()) hitEvents.Boost(payload);
 if (GetCurrentThreadId() == ue::gGameThread && hitEvents.asc.address == component &&
     tag == hitEvents.damageTag && hitEvents.asc.Live()) {
  auto ctx = LocalWorld();
  if (ctx.world && ctx.world == hitEvents.world &&
      (hitEvents.noHit || (hitEvents.heldBlock && hitEvents.blockTag &&
                           CountTag(component, hitEvents.blockTag) > 0))) return 0;
 }
 return hitEvents.original.load()(component, tag, payload);
}
