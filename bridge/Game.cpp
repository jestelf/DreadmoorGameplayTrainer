#include "BridgeCore.h"
#include "engines/UE5.h"
#include "FishValues.h"
#include <array>
#include <cwchar>

const wchar_t* const BRIDGE_PIPE = L"DreadmoorGameplayBridge060";

namespace {
 using core::R;
 using core::Rd;
 using core::Wr;
 using Addr = uintptr_t;
 using Peek = BOOL (WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);
 constexpr char FastTag[] = "GameEntityStatuses.Player.FastFishingCheat";
 constexpr char MainTag[] = "GameEntities.Player.MainChar";
 constexpr int DestroyedOrTemplate = 0x18030;
 Addr engineSlot = 0;
 core::Module gameCode;
 std::atomic<Peek> previousPeek{nullptr};

 bool RegistryReady() {
  int count = ue::ObjCount();
  return count >= 5000 && count <= 1500000 && ue::NameFromIndex(0) == "None";
 }

 struct ObjectRef {
  Addr address = 0;
  int index = -1;
  int serial = 0;

  bool Live() const {
   int count = ue::ObjCount();
   if (!address || index < 0 || index >= count || count > 1500000 || ue::ObjAt(index) != address ||
       (R<int>(address + 8) & DestroyedOrTemplate)) return false;
   Addr chunks = R<Addr>(ue::A(ue::O.GUObjectArray));
   Addr chunk = R<Addr>(chunks + 8ull * (index / 65536));
   int current = 0;
   return chunk && Rd(chunk + 24ull * (index % 65536) + 16, current) && current == serial;
  }
 };

 ObjectRef Reference(Addr address) {
  if (!address || (R<int>(address + 8) & DestroyedOrTemplate)) return {};
  int index = R<int>(address + 12);
  int count = ue::ObjCount();
  if (index < 0 || index >= count || count > 1500000 || ue::ObjAt(index) != address) return {};
  Addr chunks = R<Addr>(ue::A(ue::O.GUObjectArray));
  Addr chunk = R<Addr>(chunks + 8ull * (index / 65536));
  int serial = 0;
  if (!chunk || !Rd(chunk + 24ull * (index % 65536) + 16, serial)) return {};
  return {address, index, serial};
 }

 bool Same(const ObjectRef& a, const ObjectRef& b) {
  return a.address == b.address && a.index == b.index && a.serial == b.serial;
 }

 struct Array {
  Addr data;
  int num;
  int capacity;
 };
 static_assert(sizeof(Array) == 16);

 struct Tags {
  Array own;
  Array parents;
 };
 static_assert(sizeof(Tags) == 32);

 Addr Property(Addr object, const char* name, const char* type, int size) {
  if (!object) return 0;
  auto p = ue::FindProp(object, name);
  if (!p || p->type != type || p->size != size || p->off <= 0 || p->off > 0x10000) return 0;
  return object + p->off;
 }

 Addr ObjectField(Addr object, const char* name) {
  Addr at = Property(object, name, "ObjectProperty", 8);
  if (!at) at = Property(object, name, "ObjectPtrProperty", 8);
  return R<Addr>(at);
 }

 bool WorldOwner(Addr actor, Addr world) {
  Addr level = ue::Outer(actor);
  return level && ue::Outer(level) == world;
 }

 struct Context {
  Addr world = 0;
  Addr local = 0;
  Addr pawn = 0;
 };

 Context LocalWorld() {
  Addr engine = R<Addr>(engineSlot);
  Addr viewport = ObjectField(engine, "GameViewport");
  Addr instance = ObjectField(engine, "GameInstance");
  Addr world = ObjectField(viewport, "World");
  if (!world || ue::ObjName(world) != "MainLevel" ||
      ObjectField(world, "OwningGameInstance") != instance ||
      !ObjectField(world, "AuthorityGameMode")) return {};
  Addr driver = Property(world, "NetDriver", "ObjectProperty", 8);
  if (!driver) driver = Property(world, "NetDriver", "ObjectPtrProperty", 8);
  Addr net = 0;
  if (!driver || !Rd(driver, net) || net) return {};
  Array players{};
  if (!Rd(Property(instance, "LocalPlayers", "ArrayProperty", 16), players) ||
      players.num != 1 || players.capacity < 1 || !players.data) return {};
  Addr localPlayer = R<Addr>(players.data);
  Addr controller = ObjectField(localPlayer, "PlayerController");
  if (!Reference(controller).address || !WorldOwner(controller, world) ||
      ObjectField(controller, "Player") != localPlayer) return {};
  return {world, controller, ObjectField(controller, "Pawn")};
 }

 bool IsFishingClass(Addr actor) {
  return actor && ue::IsA(actor, "BP_FishingController_C");
 }

 bool LocalFishingActor(Addr actor, const Context& ctx) {
  return IsFishingClass(actor) && WorldOwner(actor, ctx.world) &&
      (actor == ctx.pawn || ObjectField(actor, "PlayerController") == ctx.local ||
       ObjectField(actor, "Controller") == ctx.local);
 }

 bool LocalCharacter(Addr actor, const Context& ctx) {
  return WorldOwner(actor, ctx.world) && ue::IsA(actor, "DrdPlayerCharacter");
 }

 ObjectRef controllerRef;
 ObjectRef characterRef;
 Addr lastFishWorld = 0, lastCharacterWorld = 0;
 ULONGLONG nextFishingSearch = 0, nextCharacterSearch = 0;

 ObjectRef FindController(const Context& ctx) {
  if (lastFishWorld != ctx.world) {
   controllerRef = {};
   lastFishWorld = ctx.world;
   nextFishingSearch = 0;
  }
  if (LocalFishingActor(ctx.pawn, ctx)) return Reference(ctx.pawn);
  if (controllerRef.Live() && LocalFishingActor(controllerRef.address, ctx)) return controllerRef;
  ULONGLONG now = GetTickCount64();
  if (now < nextFishingSearch) return {};
  nextFishingSearch = now + 650;
  controllerRef = {};
  int count = ue::ObjCount();
  if (count <= 0 || count > 1500000) return {};
  // Only objects outered to a level of the local world are actor candidates.
  for (int i = count - 1; i >= 0; --i) {
   Addr actor = ue::ObjAt(i);
   if (!WorldOwner(actor, ctx.world) || !LocalFishingActor(actor, ctx)) continue;
   ObjectRef found = Reference(actor);
   if (!found.address) continue;
   if (controllerRef.address) { controllerRef = {}; return {}; }
   controllerRef = found;
  }
  return controllerRef;
 }

 ObjectRef FindCharacter(const Context& ctx) {
  if (lastCharacterWorld != ctx.world) {
   characterRef = {};
   lastCharacterWorld = ctx.world;
   nextCharacterSearch = 0;
  }
  if (LocalCharacter(ctx.pawn, ctx)) return Reference(ctx.pawn);
  if (characterRef.Live() && LocalCharacter(characterRef.address, ctx)) return characterRef;
  ULONGLONG now = GetTickCount64();
  if (now < nextCharacterSearch) return {};
  nextCharacterSearch = now + 650;
  characterRef = {};
  int count = ue::ObjCount();
  if (count <= 0 || count > 1500000) return {};
  for (int i = count - 1; i >= 0; --i) {
   Addr actor = ue::ObjAt(i);
   if (!LocalCharacter(actor, ctx)) continue;
   ObjectRef found = Reference(actor);
   if (!found.address) continue;
   if (characterRef.address) { characterRef = {}; return {}; }
   characterRef = found;
  }
  return characterRef;
 }

 bool Param(const ue::Call& call, const char* name, const char* type, int bytes, const char* structure = nullptr) {
  if (!call.fn) return false;
  for (const auto& p : ue::Params(call.fn)) {
   if (p.name != name) continue;
   if (p.type != type || p.size != bytes || p.off < 0 ||
       static_cast<size_t>(p.off + bytes) > call.buf.size()) return false;
   return !structure || ue::ObjName(R<Addr>(p.field + ue::L.PropSize)) == structure;
  }
  return false;
 }

 Addr AbilityLibrary() {
  Addr obj = ue::FindByName("Default__AbilitySystemBlueprintLibrary");
  return obj && ue::ObjName(ue::ObjClass(obj)) == "AbilitySystemBlueprintLibrary" ? obj : 0;
 }

 Addr GetASC(Addr actor) {
  ue::Call call(AbilityLibrary(), "GetAbilitySystemComponent");
  if (!Param(call, "Actor", "ObjectProperty", 8) || !Param(call, "ReturnValue", "ObjectProperty", 8))
   return 0;
  if (!call.Set("Actor", actor).Go()) return 0;
  Addr component = call.Get<Addr>("ReturnValue");
  return ue::IsA(component, "AbilitySystemComponent") ? component : 0;
 }

 int CountTag(Addr component, uint64_t tag) {
  if (!tag) return -1;
  ue::Call call(component, "GetGameplayTagCount");
  if (!Param(call, "GameplayTag", "StructProperty", 8, "GameplayTag") ||
      !Param(call, "ReturnValue", "IntProperty", 4) ||
      !call.Set("GameplayTag", tag).Go()) return -1;
  return call.Get<int>("ReturnValue");
 }

 bool ValidTagCall(const ue::Call& call) {
  return Param(call, "Actor", "ObjectProperty", 8) &&
      Param(call, "GameplayTags", "StructProperty", sizeof(Tags), "GameplayTagContainer") &&
      Param(call, "bShouldReplicate", "BoolProperty", 1) &&
      Param(call, "ReturnValue", "BoolProperty", 1);
 }

 bool ChangeTag(Addr actor, uint64_t tag, bool add) {
  ue::Call call(AbilityLibrary(), add ? "AddLooseGameplayTags" : "RemoveLooseGameplayTags");
  if (!ValidTagCall(call)) return false;
  // GAS copies the borrowed one-entry array and updates its own tag and parent counts.
  const Tags tags{{reinterpret_cast<Addr>(&tag), 1, 1}, {0, 0, 0}};
  return call.Set("Actor", actor).Set("GameplayTags", tags).Set("bShouldReplicate", false).Go() &&
      call.Get<bool>("ReturnValue");
 }

 struct Instant {
  ObjectRef owner, component;
  uint64_t tag = 0;
  bool added = false;
  ULONGLONG nextCheck = 0;

  std::string Probe() {
   if (!RegistryReady()) return "";
   Addr library = AbilityLibrary();
   if (!library) return ""; // The world can still be loading.
   return ValidTagCall(ue::Call(library, "AddLooseGameplayTags")) &&
          ValidTagCall(ue::Call(library, "RemoveLooseGameplayTags")) ?
          "" : "SC_LAYOUT:GameplayTagContainer";
  }

  void Off() {
   if (added && owner.Live() && component.Live() && GetASC(owner.address) == component.address &&
       CountTag(component.address, tag) > 0) ChangeTag(owner.address, tag, false);
   owner = component = {};
   tag = 0;
   added = false;
   nextCheck = 0;
  }

  void Tick() {
   Context ctx = LocalWorld();
   ObjectRef actor = ctx.world ? FindCharacter(ctx) : ObjectRef{};
   if (!Same(actor, owner)) Off();
   if (!actor.address) { core::Status("instant", "waiting-for-character"); return; }
   auto now = GetTickCount64();
   if (now < nextCheck) return;
   nextCheck = now + 500;

   Addr asc = GetASC(actor.address);
   ObjectRef ascRef = Reference(asc);
   if (!ascRef.address) { core::Status("instant", "waiting-for-abilities"); return; }
   uint64_t fast = ue::Name(FastTag);
   uint64_t main = ue::Name(MainTag);
   if (!fast || !main) { core::Break("instant", "SC_NAME:FastFishingCheat"); return; }
   int mainCount = CountTag(asc, main);
   int fastCount = CountTag(asc, fast);
   if (mainCount < 0 || fastCount < 0) { core::Break("instant", "SC_LAYOUT:GameplayTag"); return; }
   if (!mainCount) { core::Status("instant", "waiting-for-player-tag"); return; }
   if (!Same(component, ascRef)) Off();
   owner = actor;
   component = ascRef;
   tag = fast;
   nextCheck = now + 500;
   if (!fastCount) {
    if (!Probe().empty()) {
     core::Break("instant", "SC_LAYOUT:GameplayTagContainer");
     return;
    }
    bool ok = ChangeTag(actor.address, fast, true);
    added = CountTag(asc, fast) > 0;
    if (!ok || !added) {
     core::Break("instant", "SC_LAYOUT:AddLooseGameplayTags");
     return;
    }
   }
   core::Status("instant", "fast-fishing");
  }
 } instant;

 struct FishProfile {
  ObjectRef controller;
  ObjectRef fish;
  Addr address = 0;
  Addr structure = 0;
  int size = 0;
 };

 FishProfile CurrentProfile(const ObjectRef& controller, std::string& error) {
  if (!controller.Live()) return {};
  Addr fishSlot = Property(controller.address, "StrugglingFish", "ObjectProperty", 8);
  if (!fishSlot) fishSlot = Property(controller.address, "StrugglingFish", "ObjectPtrProperty", 8);
  if (!fishSlot) { error = "SC_NAME:StrugglingFish"; return {}; }
  ObjectRef fish = Reference(R<Addr>(fishSlot));
  if (!fish.address || !ue::IsA(fish.address, "DrdStrugglingFish")) return {};
  auto prop = ue::FindProp(controller.address, "FishWeightProfile");
  if (!prop || prop->type != "StructProperty" || prop->off <= 0 || prop->off > 0x10000 ||
      prop->size < 0x90 || prop->size > 0x1000) { error = "SC_LAYOUT:FishWeightProfile"; return {}; }
  Addr structure = R<Addr>(prop->field + ue::L.PropSize);
  if (!structure || ue::ObjName(structure) != "DrdFishWeightProfile") {
   error = "SC_LAYOUT:FishWeightProfile";
   return {};
  }
  return {controller, fish, controller.address + prop->off, structure, prop->size};
 }

 template<size_t N>
 struct Settings {
  const char* key;
  const fish::Field (&fields)[N];
  std::array<fish::Value, N> values{};
  std::array<int, N> offsets{};
  FishProfile previous{};

  void Off() {
   if (previous.address && previous.controller.Live() && previous.fish.Live() &&
       ObjectField(previous.controller.address, "StrugglingFish") == previous.fish.address) {
    for (size_t i = 0; i < N; ++i) {
     Addr at = previous.address + offsets[i];
     float current = 0;
     if (Rd(at, current) && values[i].CanRestore(current)) Wr(at, values[i].original);
    }
   }
   values = {};
   previous = {};
  }

  bool Resolve(Addr structure, int size, std::array<int, N>& out) {
   auto properties = ue::Props(structure);
   for (size_t i = 0; i < N; ++i) {
    bool found = false;
    for (const auto& p : properties) {
     if (p.name != fields[i].name) continue;
     if (p.type != "FloatProperty" || p.size != 4 || p.off < 0 || p.off > size - 4)
      return false;
     out[i] = p.off;
     found = true;
     break;
    }
    if (!found) return false;
   }
   return true;
  }

  std::string Probe() {
   if (!RegistryReady()) return "";
   Addr structure = ue::FindByName("DrdFishWeightProfile");
   if (!structure) return "";
   auto type = ue::ObjName(ue::ObjClass(structure));
   auto size = R<int>(structure + ue::L.StructPropsSize);
   std::array<int, N> layout{};
   return type == "ScriptStruct" && size >= 0x90 && size <= 0x1000 &&
          Resolve(structure, size, layout) ? "" : "SC_LAYOUT:FishWeightProfile";
  }

  void Tick() {
   Context ctx = LocalWorld();
   ObjectRef controller = ctx.world ? FindController(ctx) : ObjectRef{};
   std::string error;
   FishProfile profile = CurrentProfile(controller, error);
   if (!profile.address) {
    Off();
    if (!error.empty()) { core::Break(key, error); return; }
    core::Status(key, "waiting-for-fish");
    return;
   }
   if (!Same(previous.controller, profile.controller) || !Same(previous.fish, profile.fish) ||
       previous.address != profile.address) {
    Off();
    if (!Resolve(profile.structure, profile.size, offsets)) {
     core::Break(key, "SC_LAYOUT:FishWeightProfile");
     return;
    }
    previous = profile;
   }
   // Validate the complete mode before writing any of its fields.
   std::array<float, N> current{}, next{};
   auto changes = values;
   for (size_t i = 0; i < N; ++i) {
    if (!Rd(profile.address + offsets[i], current[i]) ||
        !changes[i].Apply(current[i], fields[i].factor, next[i])) {
     core::Break(key, "SC_LAYOUT:fish-stat");
     return;
    }
   }
   for (size_t i = 0; i < N; ++i) {
    if (current[i] != next[i] && !Wr(profile.address + offsets[i], next[i])) {
     core::Break(key, "SC_FAULT");
     return;
    }
    changes[i].Commit(next[i]);
    values[i] = changes[i];
   }
   core::Status(key, "fish-profile");
  }

  core::Feature Definition() {
   return {nullptr, [this] { Off(); }, [this] { Tick(); }, [this] { return Probe(); }};
  }
 };
 Settings<3> reel{"reel", fish::Reel};
 Settings<2> fight{"fight", fish::Fight};
 Settings<2> regen{"noregen", fish::NoRegen};

 #include "Survival.h"
 #include "HitEvents.h"
 #include "ResourceCosts.h"
 #include "GameTime.h"
 #include "Items.h"

 BOOL WINAPI PumpPeek(LPMSG msg, HWND window, UINT first, UINT last, UINT flags) {
  auto original = previousPeek.load();
  BOOL result = original ? original(msg, window, first, last, flags) :
                           PeekMessageW(msg, window, first, last, flags);
  if (GetCurrentThreadId() == ue::gGameThread && core::Due()) core::Pump();
  return result;
 }

 core::Module CodeSection(core::Module image, IMAGE_NT_HEADERS64* pe) {
  auto sections = IMAGE_FIRST_SECTION(pe);
  for (unsigned i = 0; i < pe->FileHeader.NumberOfSections; ++i) {
   const auto& s = sections[i];
   if (!memcmp(s.Name, ".text", 5) && (s.Characteristics & IMAGE_SCN_MEM_EXECUTE) &&
       s.VirtualAddress < image.size && s.Misc.VirtualSize <= image.size - s.VirtualAddress)
    return {image.base + s.VirtualAddress, s.Misc.VirtualSize};
  }
  return {};
 }
}

bool Game_CheckVersion() {
 wchar_t executable[MAX_PATH]{};
 if (!GetModuleFileNameW(nullptr, executable, MAX_PATH)) return false;
 const wchar_t* file = wcsrchr(executable, L'\\');
 if (!file || _wcsicmp(file + 1, L"Dreadmoor-Win64-Shipping.exe")) return false;
 auto image = core::GetModule();
 auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(image.base);
 if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 64 || dos->e_lfanew > 4096)
  return false;
 auto pe = reinterpret_cast<IMAGE_NT_HEADERS64*>(image.base + dos->e_lfanew);
 if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64)
  return false;
 auto code = CodeSection(image, pe);
 gameCode = code;
 auto names = core::ScanUnique({
  "4C 8D 3D ?? ?? ?? ?? EB 16 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B F8 C6 05 ?? ?? ?? ?? 01 8B CB"
 }, code);
 auto objects = core::ScanUnique({
  "48 8D 05 ?? ?? ?? ?? C7 05 ?? ?? ?? ?? E8 03 00 00 48 8D 0D ?? ?? ?? ?? 48 89 05 ?? ?? ?? ?? C6 05 ?? ?? ?? ?? 01 48 83 C4 28 E9"
 }, code);
 auto engine = core::ScanUnique({
  "48 8B 05 ?? ?? ?? ?? 48 8B 88 20 09 00 00 48 85 C9 74 4E E8 ?? ?? ?? ??"
 }, code);
 auto processEvent = core::ScanUnique({
  "40 55 56 57 41 54 41 55 41 56 41 57 48 81 EC 00 01 00 00 48 8D 6C 24 30 48 89 9D 28 01 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C5 48 89 85 C0 00 00 00 8B 41 08 4D 8B F0 48 8B FA 4C 8B F9"
 }, code);
 if (!names || !objects || !engine || !processEvent) return false;
 auto pool = core::Rip(names, 3, 7);
 auto objectArray = core::Rip(objects, 3, 7);
 engineSlot = core::Rip(engine, 3, 7);
 auto inImage = [&](Addr address) { return address >= image.base && address < image.base + image.size; };
 if (!inImage(pool) || !inImage(objectArray) || !inImage(engineSlot)) return false;
 ue::O.NamePool = pool - image.base;
 ue::O.GUObjectArray = objectArray - image.base;
 ue::O.ProcessEvent = processEvent - image.base;
 ue::L.ArrChunks = 0;
 ue::L.ArrCount = 20;
 return true;
}

bool Game_InstallHook() {
 auto begin = GetTickCount64();
 while (GetTickCount64() - begin < 10000) {
  ue::gGameThread = ue::FindGameThread();
  if (ue::gGameThread && RegistryReady()) break;
  Sleep(50);
 }
 if (!ue::gGameThread || !RegistryReady()) return false;
 Addr defaultObject = ue::FindByName("Default__Object");
 Addr processEvent = ue::A(ue::O.ProcessEvent);
 if (!defaultObject || R<Addr>(R<Addr>(defaultObject) + 76 * 8) != processEvent) return false;
 ue::gOrigPE = reinterpret_cast<ue::PEFn>(processEvent);
 HMODULE pin = nullptr;
 if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                         reinterpret_cast<LPCWSTR>(&PumpPeek), &pin)) return false;
 core::SetTickInterval(50);
 previousPeek.store(reinterpret_cast<Peek>(
  core::HookIAT(nullptr, "USER32.dll", "PeekMessageW", reinterpret_cast<void*>(&PumpPeek))));
 return previousPeek.load() != nullptr;
}

void Game_Register() {
 core::SetReady([] { return LocalWorld().world != 0; });
 core::AddFeature("instant", {nullptr, [] { instant.Off(); }, [] { instant.Tick(); },
                              [] { return instant.Probe(); }});
 core::AddFeature("reel", reel.Definition());
 core::AddFeature("fight", fight.Definition());
 core::AddFeature("noregen", regen.Definition());
 core::AddFeature("god", {nullptr, [] { god.Off(); }, [] { god.Tick(); }, [] { return god.Probe(); }});
 core::AddFeature("stamina", {nullptr, nullptr, RestoreStamina, ProbeStamina});
 core::AddFeature("fuel", {nullptr, nullptr, RestoreFuel, ProbeFuel});
 core::AddFeature("hull", {nullptr, nullptr, RestoreHull, ProbeHull});
 core::AddFeature("boatspeed", {nullptr, [] { boatSpeed.Off(); }, [] { boatSpeed.Tick(); },
                                [] { return boatSpeed.Probe(); }});
 core::AddFeature("nohit", hitEvents.Definition("nohit", HitEvents::NoHit));
 core::AddFeature("perfectblock", hitEvents.Definition("perfectblock", HitEvents::Block));
 core::AddFeature("freecraft", costs::Feature("freecraft", costs::Craft));
 core::AddFeature("materials", costs::Feature("materials", costs::Materials));
 core::AddFeature("freelarva", costs::Feature("freelarva", costs::Larva));
 core::AddFeature("questcost", costs::Feature("questcost", costs::Quest));
 core::AddFeature("onehit", hitEvents.Definition("onehit", HitEvents::OneHit));
 core::AddFeature("pausetime", {nullptr, [] { gametime::freeze.Off(); }, [] { gametime::freeze.Tick(); }, gametime::Probe});
 core::AddAction("craft_pinned", costs::CraftPinned);
 core::AddAction("make_day", gametime::Day);
 core::AddAction("give_ingredients", items::Ingredients);
 core::AddAction("give_output", items::Output);
 core::AddParam("itemcount", &items::amount);
 core::AddAction("make_night", gametime::Night);
}
