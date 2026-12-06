// Game clock: stock BP_GameplayTimeSubsystem events. SetGameTime moves the Ultra Dynamic Sky clock
// (hours, minutes, seconds); the native subsystem keeps its own day number. SetGameTimePaused sets
// the sky's "Time Speed" to 0 or back to the subsystem's TimeSpeed.
namespace gametime {
 constexpr int64_t TicksPerHour = 36000000000ll; // FTimespan ticks are 100 ns

 Addr Subsystem(Addr world) {
  if (!world) return 0;
  int count = ue::ObjCount();
  if (count <= 0 || count > 1500000) return 0;
  Addr found = 0;
  for (int i = count - 1; i >= 0; --i) {
   Addr object = ue::ObjAt(i);
   if (!object || ue::Outer(object) != world || !ue::IsA(object, "DrdGameplayTimeSubsystem") ||
       !Reference(object).address) continue;
   if (found) return 0; // ambiguous
   found = object;
  }
  return found;
 }

 Addr cached = 0, cachedWorld = 0;
 Addr Current(Addr world) {
  if (cachedWorld == world && cached && Reference(cached).address && ue::Outer(cached) == world) return cached;
  cachedWorld = world;
  return cached = Subsystem(world);
 }

 bool Pause(Addr system, bool paused) {
  ue::Call call(system, "SetGameTimePaused");
  return Param(call, "bPaused", "BoolProperty", 1) && call.Set("bPaused", paused).Go();
 }

 // UDS "Time Speed", or NaN when it cannot be read.
 double SkySpeed(Addr system) {
  Addr sky = ObjectField(system, "UDS");
  if (!sky || !Reference(sky).address) return NAN;
  auto p = ue::FindProp(sky, "Time Speed");
  double value = NAN;
  if (!p || p->size != 8 || p->off <= 0 || p->off > 0x10000) return NAN;
  if (p->type == "DoubleProperty") Rd(sky + p->off, value);
  else if (p->type == "FloatProperty") { float f = 0; if (Rd(sky + p->off, f)) value = f; }
  return value;
 }

 std::string Probe() {
  if (!RegistryReady()) return "";
  Addr cls = ue::FindByName("BP_GameplayTimeSubsystem_C");
  if (!cls) return "";
  Addr pause = ue::FindByName("SetGameTimePaused");
  Addr set = ue::FindByName("SetGameTime");
  return pause && set ? "" : "SC_NAME:GameplayTimeSubsystem";
 }

 struct Freeze {
  Addr world = 0, system = 0;
  bool paused = false;
  ULONGLONG next = 0;

  void Off() {
   if (paused && system && Reference(system).address && LocalWorld().world == world) Pause(system, false);
   paused = false;
   world = system = 0;
  }

  void Tick() {
   Context ctx = LocalWorld();
   if (ctx.world != world) { Off(); world = ctx.world; }
   if (!world) { core::Status("pausetime", "waiting-for-world"); return; }
   ULONGLONG now = GetTickCount64();
   if (now < next) return;
   next = now + 500;
   Addr current = Current(world);
   if (!current) { core::Status("pausetime", "waiting-for-clock"); return; }
   if (current != system) { Off(); world = ctx.world; system = current; }
   // Sleeping or a scripted scene can restore the speed; pause again when that happens.
   double speed = SkySpeed(system);
   if (paused && speed == 0.0) { core::Status("pausetime", "paused"); return; }
   if (paused && std::isnan(speed)) return; // cannot observe a reset; keep the single stock call
   if (!Pause(system, true)) { core::Break("pausetime", "SC_LAYOUT:SetGameTimePaused"); return; }
   paused = true;
   core::Status("pausetime", std::isnan(speed) ? "paused-unverified" : "paused");
  }
 } freeze;

 std::string SetHour(int hour) {
  Context ctx = LocalWorld();
  if (!ctx.world) return "err load-a-save";
  Addr system = Current(ctx.world);
  if (!system) return "err SC_NAME:GameplayTimeSubsystem";
  ue::Call call(system, "SetGameTime");
  if (!Param(call, "NewGameTime", "StructProperty", 8, "Timespan")) return "err SC_LAYOUT:SetGameTime";
  int64_t ticks = TicksPerHour * hour;
  if (!call.Set("NewGameTime", ticks).Go()) return "err SC_FAULT:SetGameTime";
  return "ok time-set";
 }

 std::string Day(std::istringstream&) { return SetHour(12); }
 std::string Night(std::istringstream&) { return SetHour(23); }
}
