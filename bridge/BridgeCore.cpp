#include "BridgeCore.h"
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <vector>

namespace {
 struct Entry { core::Feature f; bool want=false, active=false; std::string status, broken, breakReq; };
 std::map<std::string, Entry> gFeatures;
 std::map<std::string,std::vector<std::string>> gConflicts;
 std::map<std::string, std::function<std::string(std::istringstream&)>> gActions;
 std::map<std::string, float*> gParams;
 std::function<bool()> gReady;
 std::function<std::string()> gFeatureGate;
 std::mutex gReg;
 std::atomic<bool> gOffAll{false};
 bool gHooked=false, gVersionOk=false;
 int gTickMs=100; ULONGLONG gNextTick=0;
 uintptr_t gBase=0;

 struct Job { std::string in, out; HANDLE done; };
 std::mutex gLock; std::deque<Job*> gJobs; std::atomic<int> gPending{0};
 thread_local bool tInside=false;

 // Вызов кода функции с защитой: исключение C++ или нарушение доступа → false, игра продолжает работать.
 void CallCpp(const std::function<void()>& f, bool& ok){ try{ f(); ok=true; }catch(...){ ok=false; } }
 bool Guarded(const std::function<void()>& f){ if(!f) return true; bool ok=false; __try{ CallCpp(f,ok); }__except(EXCEPTION_EXECUTE_HANDLER){ ok=false; } return ok; }
 void ProbeCpp(const std::function<std::string()>& p, std::string* out){ try{ *out=p(); }catch(...){ *out="SC_PROBE"; } }
 void ProbeGuarded(const std::function<std::string()>& p, std::string* out){ __try{ ProbeCpp(p,out); }__except(EXCEPTION_EXECUTE_HANDLER){ *out="SC_PROBE"; } }
 std::string Token(std::string s){ for(char& c:s) if(c==' '||c=='\t'||c=='|'||c=='=') c='_'; return s; }
 std::string FeatureGateReason(){std::string reason;if(gFeatureGate && !Guarded([&]{reason=gFeatureGate();}))return "E_GATE_FAULT";return reason;}

 // Выключить функцию и, если указана причина, пометить её неработающей в этой сборке игры.
 void Disable(Entry& e, const std::string& why){
  if(e.active) Guarded(e.f.off);
  e.active=false; e.want=false; e.status.clear(); e.breakReq.clear();
  if(!why.empty()) e.broken=Token(why);
 }
 // Включить или продержать функцию; сбой или core::Break внутри → выключение и пометка.
 bool Step(Entry& e, bool first){
  bool ok=true;
  if(first){ ok=Guarded(e.f.on); if(ok) e.active=true; }
  if(ok && e.breakReq.empty()) ok=Guarded(e.f.tick);
  if(!ok){ e.active=e.active||first; Disable(e,"SC_FAULT"); return false; }
  if(!e.breakReq.empty()){ std::string why=e.breakReq; e.active=true; Disable(e,why); return false; }
  return true;
 }

 std::string Caps(){
  std::ostringstream o; o<<"ok"; std::lock_guard<std::mutex> g(gReg);
  for(auto& kv:gFeatures) o<<" "<<kv.first<<"="<<(kv.second.broken.empty()?"ok":kv.second.broken);
  return o.str();
 }

 std::string Exec(const std::string& line){
  std::istringstream in(line); std::string cmd; in>>cmd;
  if(cmd=="hello"){ size_t broken=0; { std::lock_guard<std::mutex> g(gReg); for(auto& kv:gFeatures) if(!kv.second.broken.empty()) broken++; }
   return "ok bridge features="+std::to_string(gFeatures.size())+" broken="+std::to_string(broken); }
  if(cmd=="caps") return Caps();
  if(cmd=="get"){ std::string what; in>>what; if(what=="ready"){auto reason=FeatureGateReason();if(!reason.empty())return "err "+reason; bool ok=true; if(gReady && !Guarded([&]{ ok=gReady(); })) ok=false; return ok?"ok":"err нет игрока (загрузите сохранение)"; } return "err неизвестная команда"; }
  if(cmd=="set"){
   std::string k; int v=0; in>>k>>v; std::lock_guard<std::mutex> g(gReg);
   auto it=gFeatures.find(k); if(it==gFeatures.end()) return "err неизвестная функция "+k;
   Entry& e=it->second;
   if(v!=0){auto reason=FeatureGateReason();if(!reason.empty())return "err "+reason;}
   if(v!=0 && !e.broken.empty()) return "err SC_BROKEN "+k+" "+e.broken;
   e.want=v!=0;
   if(e.want)for(const auto& other:gConflicts[k]){auto conflict=gFeatures.find(other);if(conflict!=gFeatures.end())Disable(conflict->second,"");}
   if(e.want && !e.active){ if(!Step(e,true)) return "err SC_BROKEN "+k+" "+e.broken; }
   else if(!e.want && e.active) Disable(e,"");
   return "ok "+k+"="+(e.want?"1":"0")+(e.status.empty()?"":" "+e.status);
  }
  if(cmd=="state"){ std::ostringstream o; o<<"ok"; std::lock_guard<std::mutex> g(gReg); for(auto& kv:gFeatures) o<<" "<<kv.first<<"="<<(kv.second.active?1:0); o<<" |"; for(auto& kv:gFeatures) if(!kv.second.status.empty()) o<<" "<<kv.first<<":"<<kv.second.status; return o.str(); }
  if(cmd=="mul"){ std::string k; float v=0; in>>k>>v; auto it=gParams.find(k); if(it==gParams.end()) return "err неизвестный параметр "+k; if(!(v>0)) return "err значение"; *it->second=v; return "ok "+k+"="+std::to_string(v); }
  if(cmd=="act"){ std::string n; in>>n; auto it=gActions.find(n); if(it==gActions.end()) return "err неизвестное действие "+n; return it->second(in); }
  return "err неизвестная команда";
 }
 void DoJob(Job* j){ try{ j->out=Exec(j->in); }catch(...){ j->out="err исключение"; } }
 bool TryJob(Job* j){ __try{ DoJob(j); return true; }__except(EXCEPTION_EXECUTE_HANDLER){ return false; } }
 void RunJobs(){
  std::deque<Job*> run; { std::lock_guard<std::mutex> g(gLock); run.swap(gJobs); gPending=0; }
  for(Job* j:run){ if(!TryJob(j)) j->out="err сбой при выполнении (команда отменена)"; SetEvent(j->done); }
 }
 void TickAll(){
  std::lock_guard<std::mutex> g(gReg);
  if(gOffAll.exchange(false)) for(auto& kv:gFeatures) Disable(kv.second,"");
  auto reason=FeatureGateReason();if(!reason.empty()){for(auto& kv:gFeatures)if(kv.second.active)Disable(kv.second,"");return;}
  ULONGLONG now=GetTickCount64(); if(now<gNextTick) return; gNextTick=now+gTickMs;
  for(auto& kv:gFeatures){ Entry& e=kv.second; if(e.active) Step(e,false); }
 }
 void TickGuarded(){ try{ TickAll(); }catch(...){} }
 bool TryTick(){ __try{ TickGuarded(); return true; }__except(EXCEPTION_EXECUTE_HANDLER){ return false; } }

 std::string RunOnGame(const std::string& s){
  Job j{s,"",CreateEventW(nullptr,TRUE,FALSE,nullptr)}; { std::lock_guard<std::mutex> g(gLock); gJobs.push_back(&j); gPending=1; }
  if(WaitForSingleObject(j.done,5000)!=WAIT_OBJECT_0){
   { std::lock_guard<std::mutex> g(gLock); for(auto it=gJobs.begin();it!=gJobs.end();++it) if(*it==&j){ gJobs.erase(it); CloseHandle(j.done); return "err игра не ответила (пауза или загрузка)"; } }
   WaitForSingleObject(j.done,INFINITE); }
  CloseHandle(j.done); return j.out;
 }

 // Канал на несколько клиентов. Клиент, который включал функции, при отключении выключает их все.
 DWORD WINAPI ClientThread(LPVOID arg){
  HANDLE h=(HANDLE)arg; bool owner=false; std::vector<char> buf(65536);
  for(;;){ DWORD n=0; if(!ReadFile(h,buf.data(),(DWORD)buf.size()-1,&n,nullptr)||n==0) break; std::string req(buf.data(),n);
   if(req.rfind("set ",0)==0 || req.rfind("mul ",0)==0) owner=true;
   std::string resp= !gVersionOk? "err перехват не установлен (другая версия игры)" : req=="ping"? (gHooked?"ok":"err перехват не установлен (другая версия игры)") : req=="caps"? Caps() : RunOnGame(req);
   DWORD w; if(!WriteFile(h,resp.data(),(DWORD)resp.size(),&w,nullptr)) break; }
  if(owner) gOffAll=true;
  DisconnectNamedPipe(h); CloseHandle(h); return 0;
 }
 DWORD WINAPI PipeThread(LPVOID){
  std::wstring name=std::wstring(L"\\\\.\\pipe\\")+BRIDGE_PIPE;
  for(;;){
   HANDLE h=CreateNamedPipeW(name.c_str(),PIPE_ACCESS_DUPLEX,PIPE_TYPE_MESSAGE|PIPE_READMODE_MESSAGE|PIPE_WAIT,PIPE_UNLIMITED_INSTANCES,1<<20,1<<20,0,nullptr);
   if(h==INVALID_HANDLE_VALUE){ Sleep(1000); continue; }
   if(ConnectNamedPipe(h,nullptr)||GetLastError()==ERROR_PIPE_CONNECTED) CloseHandle(CreateThread(nullptr,0,ClientThread,h,0,nullptr));
   else CloseHandle(h);
  }
 }
 DWORD WINAPI Init(LPVOID){
  gBase=(uintptr_t)GetModuleHandleW(nullptr);
  gVersionOk=Game_CheckVersion();
  if(!gVersionOk)return 0;
  Game_Register();
  // Самопроверка до перехвата: функции, несовместимые с этой сборкой, помечаются и не включаются, остальные работают.
  { std::lock_guard<std::mutex> g(gReg); for(auto& kv:gFeatures) if(kv.second.f.probe){ std::string why; ProbeGuarded(kv.second.f.probe,&why); if(!why.empty()) kv.second.broken=Token(why); } }
  gHooked=Game_InstallHook();
  PipeThread(nullptr); return 0;
 }
}

namespace core {
 void AddFeature(const std::string& key, Feature f){ std::lock_guard<std::mutex> g(gReg); gFeatures[key].f=f; }
 void AddConflict(const std::string& first,const std::string& second){gConflicts[first].push_back(second);gConflicts[second].push_back(first);}
 void AddAction(const std::string& name, std::function<std::string(std::istringstream&)> fn){ gActions[name]=fn; }
 void AddParam(const std::string& key, float* value){ gParams[key]=value; }
 void Status(const std::string& key, const std::string& text){ auto it=gFeatures.find(key); if(it!=gFeatures.end()) it->second.status=text; }
 bool IsOn(const std::string& key){ auto it=gFeatures.find(key); return it!=gFeatures.end() && it->second.active; }
 void Break(const std::string& key, const std::string& reason){ auto it=gFeatures.find(key); if(it!=gFeatures.end()) it->second.breakReq=reason.empty()?"SC_FAULT":reason; }
 void SetReady(std::function<bool()> ready){ gReady=ready; }
 void SetFeatureGate(std::function<std::string()> gate){gFeatureGate=gate;}
 std::string Broken(const std::string& key){ auto it=gFeatures.find(key); return it==gFeatures.end()?std::string():it->second.broken; }
 void SetTickInterval(int ms){ gTickMs=ms<10?10:ms; }
 uintptr_t Base(){ return gBase; }
 void Pump(){
  if(tInside) return; tInside=true;
  if(gPending.load(std::memory_order_relaxed)) RunJobs();
  TryTick();
  tInside=false;
 }
 bool Detour(void* target, size_t len, void* detour, void** original){
  if(len<14) return false;
  uint8_t* t=(uint8_t*)target;
  uint8_t* tramp=(uint8_t*)VirtualAlloc(nullptr,len+14,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE); if(!tramp) return false;
  memcpy(tramp,t,len); uint8_t back[14]={0xFF,0x25,0,0,0,0}; uintptr_t ret=(uintptr_t)t+len; memcpy(back+6,&ret,8); memcpy(tramp+len,back,14);
  *original=tramp;
  uint8_t patch[64]; memset(patch,0x90,sizeof(patch)); patch[0]=0xFF; patch[1]=0x25; memset(patch+2,0,4); uintptr_t to=(uintptr_t)detour; memcpy(patch+6,&to,8);
  DWORD old; if(!VirtualProtect(t,len,PAGE_EXECUTE_READWRITE,&old)) return false;
  memcpy(t,patch,len<sizeof(patch)?len:sizeof(patch)); VirtualProtect(t,len,old,&old); FlushInstructionCache(GetCurrentProcess(),t,len);
  return true;
 }
 bool Due(){ return gPending.load(std::memory_order_relaxed) || gOffAll.load(std::memory_order_relaxed) || GetTickCount64()>=gNextTick; }
 static void** IATSlot(HMODULE importer, const char* dll, const char* func){
  auto base=(uint8_t*)(importer?importer:GetModuleHandleW(nullptr)); auto nt=(IMAGE_NT_HEADERS64*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
  auto dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if(!dir.VirtualAddress) return nullptr;
  for(auto imp=(IMAGE_IMPORT_DESCRIPTOR*)(base+dir.VirtualAddress);imp->Name;imp++){
   if(_stricmp((char*)(base+imp->Name),dll)) continue;
   auto names=(IMAGE_THUNK_DATA64*)(base+(imp->OriginalFirstThunk?imp->OriginalFirstThunk:imp->FirstThunk)); auto addrs=(IMAGE_THUNK_DATA64*)(base+imp->FirstThunk);
   for(;names->u1.AddressOfData;names++,addrs++){ if(IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue; auto n=(IMAGE_IMPORT_BY_NAME*)(base+names->u1.AddressOfData); if(!strcmp((char*)n->Name,func)) return (void**)&addrs->u1.Function; }
  }
  return nullptr;
 }
 static bool SwapSlot(void** slot, void* expect, void* value){ DWORD old; if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old)) return false; void* was=InterlockedCompareExchangePointer(slot,value,expect); VirtualProtect(slot,sizeof(void*),old,&old); return was==expect; }
 void* HookIAT(HMODULE importer, const char* dll, const char* func, void* detour){ void** s=IATSlot(importer,dll,func); if(!s) return nullptr; void* orig=*s; return SwapSlot(s,orig,detour)?orig:nullptr; }
 bool UnhookIAT(HMODULE importer, const char* dll, const char* func, void* original){ void** s=IATSlot(importer,dll,func); return s && SwapSlot(s,*s,original); }
 void* HookVTable(void** vtable, int index, void* detour){
  void* orig=vtable[index]; DWORD old;
  if(!VirtualProtect(&vtable[index],sizeof(void*),PAGE_EXECUTE_READWRITE,&old)) return nullptr;
  vtable[index]=detour; VirtualProtect(&vtable[index],sizeof(void*),old,&old); return orig;
 }
 Module GetModule(const wchar_t* name){
  Module m; HMODULE h=GetModuleHandleW(name); if(!h) return m;
  auto dos=(IMAGE_DOS_HEADER*)h; auto nt=(IMAGE_NT_HEADERS64*)((uintptr_t)h+dos->e_lfanew);
  m.base=(uintptr_t)h; m.size=nt->OptionalHeader.SizeOfImage; return m;
 }
 std::vector<uintptr_t> ScanAll(const char* pattern, size_t max, Module m){
  std::vector<uintptr_t> out;
  std::vector<int> pat; for(const char* p=pattern;*p;){ if(*p==' '){ p++; continue; } if(*p=='?'){ pat.push_back(-1); while(*p=='?') p++; continue; } char hx[3]={p[0],p[1],0}; pat.push_back((int)strtoul(hx,nullptr,16)); p+=2; }
  if(!m.base || pat.empty() || m.size<pat.size() || !max) return out;
  MEMORY_BASIC_INFORMATION mbi; uintptr_t a=m.base, end=m.base+m.size;
  while(a<end && VirtualQuery((void*)a,&mbi,sizeof(mbi))){
   uintptr_t rs=(uintptr_t)mbi.BaseAddress, re=rs+mbi.RegionSize; if(re>end) re=end; if(rs<a) rs=a;
   bool ok=mbi.State==MEM_COMMIT && !(mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS));
   if(ok && re-rs>=pat.size()){ const uint8_t* b=(const uint8_t*)rs; size_t n=re-rs-pat.size();
    for(size_t i=0;i<=n;i++){ size_t k=0; for(;k<pat.size();k++) if(pat[k]>=0 && b[i+k]!=pat[k]) break; if(k==pat.size()){ out.push_back(rs+i); if(out.size()>=max) return out; } } }
   a=re;
  }
  return out;
 }
 uintptr_t Scan(const char* pattern, Module m){ auto v=ScanAll(pattern,1,m); return v.empty()?0:v[0]; }
 uintptr_t ScanUnique(std::initializer_list<const char*> patterns, Module m){
  for(const char* p:patterns){ auto v=ScanAll(p,2,m); if(v.size()==1) return v[0]; }
  return 0;
 }
 bool Match(uintptr_t at, const char* pattern){
  size_t i=0;
  for(const char* p=pattern;*p;){ if(*p==' '){ p++; continue; } if(*p=='?'){ while(*p=='?') p++; i++; continue; }
   char hx[3]={p[0],p[1],0}; uint8_t b; if(!Rd(at+i,b) || b!=(uint8_t)strtoul(hx,nullptr,16)) return false; p+=2; i++; }
  return i>0;
 }
 int InsnLen(const uint8_t* p){
  int i=0; bool rexw=false, opsz=false;
  while(p[i]==0x66||p[i]==0xF2||p[i]==0xF3){ if(p[i]==0x66) opsz=true; i++; }
  if((p[i]&0xF0)==0x40){ rexw=(p[i]&8)!=0; i++; }
  uint8_t op=p[i++]; int imm=0; bool modrm=false;
  if(op>=0x50 && op<=0x5F) return i;
  if(op==0x90||op==0xCC) return i;
  if(op==0x0F){ uint8_t o2=p[i++]; if(o2==0x10||o2==0x11||o2==0x28||o2==0x29||o2==0x57||o2==0x1F||o2==0xB6||o2==0xB7||o2==0xBE||o2==0xBF) modrm=true; else return -1; }
  else if(op==0x88||op==0x89||op==0x8A||op==0x8B||op==0x8D||op==0x01||op==0x03||op==0x29||op==0x2B||op==0x31||op==0x33||op==0x39||op==0x3B||op==0x85||op==0x84||op==0x09||op==0x0B||op==0x21||op==0x23) modrm=true;
  else if(op==0x80||op==0x83||op==0xC6){ modrm=true; imm=1; }
  else if(op==0x81||op==0xC7){ modrm=true; imm=opsz?2:4; }
  else if(op>=0xB8 && op<=0xBF) return i+(rexw?8:4);
  else if(op==0x6A) return i+1; else if(op==0x68) return i+4;
  else return -1;
  if(modrm){ uint8_t m=p[i++]; int mod=m>>6, rm=m&7;
   if(mod!=3 && rm==4){ uint8_t sib=p[i++]; if(mod==0 && (sib&7)==5) i+=4; }
   if(mod==0 && rm==5) return -1;   // RIP-относительный адрес — в трамплин переносить нельзя
   if(mod==1) i+=1; else if(mod==2) i+=4; }
  return i+imm;
 }
 bool DetourAuto(void* target, void* detour, void** original){
  const uint8_t* f=(const uint8_t*)target; size_t n=0;
  while(n<14){ int l=InsnLen(f+n); if(l<=0) return false; n+=l; }
  return Detour(target,n,detour,original);
 }
 uintptr_t Chain(uintptr_t base, std::initializer_list<int> offsets){
  uintptr_t a=base; size_t i=0, n=offsets.size();
  for(int o:offsets){ if(++i==n) return a+o; if(!Rd(a+o,a) || !a) return 0; }
  return a;
 }
}

BOOL APIENTRY DllMain(HMODULE m, DWORD r, LPVOID){ if(r==DLL_PROCESS_ATTACH){ DisableThreadLibraryCalls(m); CloseHandle(CreateThread(nullptr,0,Init,nullptr,0,nullptr)); } return TRUE; }
