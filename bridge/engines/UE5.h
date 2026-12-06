#pragma once
// Помощники для игр на Unreal Engine 5: имена, объекты, свойства, вызов UFunction, перехват ProcessEvent.
// Подключается из bridge/Game.cpp: #include "engines/UE5.h", затем заполнить ue::O в Game_InstallHook.
// Смещения ниже проверены на UE 5.5 (Cronos). Для другой версии движка сверить их дампом (Tools/ue_dump) и поправить в ue::L.
#include "../BridgeCore.h"
#include <atomic>
#include <string>
#include <unordered_map>
#include <vector>

namespace ue {
 using core::R; using core::Rd; using core::Wr; using core::Readable;

 // Адреса конкретной сборки игры (RVA) — заполняет Game.cpp.
 struct Offsets { uintptr_t GUObjectArray=0, NamePool=0, ProcessEvent=0; size_t ProcessEventLen=0; };
 inline Offsets O;

 // Раскладка структур движка (UE 5.5).
 struct Layout {
  int ObjClass=0x10, ObjName=0x18, ObjOuter=0x20, ObjFlags=0x08;
  int ArrChunks=0x10, ArrCount=0x24, ItemSize=0x18, ItemPtr=0x00;
  int StructSuper=0x40, StructChildren=0x48, StructChildProps=0x50, StructPropsSize=0x58, StructScript=0x60, FieldNext=0x28;
  int FFieldClass=0x08, FFieldClassName=0, FFieldNext=0x18, FFieldName=0x20, PropElemSize=0x34, PropFlags=0x38, PropOffset=0x44, PropSize=0x70;
 };
 inline Layout L;

 inline uintptr_t A(uintptr_t rva){ return core::Base()+rva; }

 // ---- имена ----
 inline std::string NameFromIndex(uint32_t id){
  uint32_t block=id>>16, off=(id&0xFFFF)*2; if(block>=8192) return "";
  uintptr_t blk=R<uintptr_t>(A(O.NamePool)+0x10+8ull*block); if(!blk) return "";
  uintptr_t e=blk+off; uint16_t hdr=R<uint16_t>(e); int len=hdr>>6; bool wide=hdr&1; if(len<=0||len>1024) return "";
  std::string s; s.reserve(len);
  for(int i=0;i<len;i++){ if(wide){ wchar_t c=R<wchar_t>(e+2+2*i); s+=(c<128?(char)c:'?'); } else s+=R<char>(e+2+i); }
  return s;
 }
 inline std::string FNameStr(uintptr_t fname){ uint32_t idx=R<uint32_t>(fname), num=R<uint32_t>(fname+4); std::string s=NameFromIndex(idx); if(num) s+="_"+std::to_string(num-1); return s; }
 // Индекс имени по строке (для параметров FName и FGameplayTag). Медленно — результат кэшируется в Name().
 inline uint32_t FindNameIndex(const std::string& want){
  uint32_t cur=R<uint32_t>(A(O.NamePool)+8), curOff=R<uint32_t>(A(O.NamePool)+0xC);
  for(uint32_t b=0;b<=cur && b<8192;b++){
   uintptr_t blk=R<uintptr_t>(A(O.NamePool)+0x10+8ull*b); if(!blk) continue;
   uint32_t limit=(b==cur)?curOff:0x20000;
   for(uint32_t off=0;off+2<limit;){ uint16_t hdr=R<uint16_t>(blk+off); int len=hdr>>6; bool wide=hdr&1; if(len==0) break;
    if(!wide && (size_t)len==want.size()){ bool eq=true; for(int i=0;i<len && eq;i++) eq=R<char>(blk+off+2+i)==want[i]; if(eq) return (b<<16)|(off/2); }
    uint32_t sz=2+(wide?2*len:len); off+=(sz+1)&~1u; }
  }
  return 0xFFFFFFFF;
 }
 inline uint64_t Name(const std::string& s){ static std::unordered_map<std::string,uint32_t> c; auto it=c.find(s); if(it!=c.end()) return it->second; uint32_t i=FindNameIndex(s); if(i!=0xFFFFFFFF) c[s]=i; return i==0xFFFFFFFF?0:i; }

 // ---- объекты ----
 inline uintptr_t ObjClass(uintptr_t o){ return R<uintptr_t>(o+L.ObjClass); }
 inline std::string ObjName(uintptr_t o){ return FNameStr(o+L.ObjName); }
 inline uintptr_t Outer(uintptr_t o){ return R<uintptr_t>(o+L.ObjOuter); }
 inline int ObjCount(){ return R<int>(A(O.GUObjectArray)+L.ArrCount); }
 inline uintptr_t ObjAt(int i){ uintptr_t chunks=R<uintptr_t>(A(O.GUObjectArray)+L.ArrChunks); if(!chunks) return 0; uintptr_t chunk=R<uintptr_t>(chunks+8ull*(i/65536)); if(!chunk) return 0; return R<uintptr_t>(chunk+(uintptr_t)L.ItemSize*(i%65536)+L.ItemPtr); }
 inline uintptr_t Super(uintptr_t st){ return R<uintptr_t>(st+L.StructSuper); }
 inline bool IsA(uintptr_t o,const char* cls){ int d=0; for(uintptr_t c=ObjClass(o);c && d<64;c=Super(c),d++) if(ObjName(c)==cls) return true; return false; }
 inline bool Derives(uintptr_t cls,uintptr_t base){ int d=0; for(uintptr_t c=cls;c && d<64;c=Super(c),d++) if(c==base) return true; return false; }
 inline bool IsTemplate(uintptr_t o){ return (R<uint32_t>(o+L.ObjFlags)&0x30)!=0; }   // CDO или архетип
 inline uintptr_t FindFirst(const char* cls){ int n=ObjCount(); for(int i=0;i<n;i++){ uintptr_t o=ObjAt(i); if(o && !IsTemplate(o) && IsA(o,cls)) return o; } return 0; }
 // Объект по точному имени (класс UClass, Default__X и т. п.), с кэшем.
 inline uintptr_t FindByName(const char* name){ static std::unordered_map<std::string,uintptr_t> c; auto it=c.find(name); if(it!=c.end() && Readable(it->second)) return it->second;
  int n=ObjCount(); for(int i=0;i<n;i++){ uintptr_t o=ObjAt(i); if(o && ObjName(o)==name){ c[name]=o; return o; } } return 0; }
 // Все живые экземпляры класса (проверка наследования кэшируется по классу).
 inline void FindAll(uintptr_t cls,std::vector<uintptr_t>& out){ static std::unordered_map<uintptr_t,std::unordered_map<uintptr_t,bool>> cache; auto& m=cache[cls]; out.clear();
  int n=ObjCount(); for(int i=0;i<n;i++){ uintptr_t o=ObjAt(i); if(!o) continue; uintptr_t c=ObjClass(o); if(!c) continue; auto it=m.find(c); bool y; if(it==m.end()){ y=Derives(c,cls); m[c]=y; } else y=it->second; if(y && !IsTemplate(o)) out.push_back(o); } }

 // ---- свойства ----
 struct Prop { std::string name,type; int off=0,size=0; uintptr_t field=0; };
 inline Prop PropInfo(uintptr_t f){ Prop r; r.name=FNameStr(f+L.FFieldName); r.type=FNameStr(R<uintptr_t>(f+L.FFieldClass)+L.FFieldClassName); r.off=R<int>(f+L.PropOffset); r.size=R<int>(f+L.PropElemSize); r.field=f; return r; }
 inline std::vector<Prop> Props(uintptr_t cls){ std::vector<Prop> v; int d=0; for(uintptr_t c=cls;c && d<64;c=Super(c),d++){ int k=0; for(uintptr_t f=R<uintptr_t>(c+L.StructChildProps);f && k<4096;f=R<uintptr_t>(f+L.FFieldNext),k++) v.push_back(PropInfo(f)); } return v; }
 inline const Prop* FindProp(uintptr_t obj,const char* name){ static std::unordered_map<std::string,Prop> c; std::string k=std::to_string(ObjClass(obj))+":"+name; auto it=c.find(k); if(it!=c.end()) return it->second.field?&it->second:nullptr;
  Prop found; for(auto& p:Props(ObjClass(obj))) if(p.name==name){ found=p; break; } c[k]=found; return found.field?&c[k]:nullptr; }
 inline int Off(uintptr_t obj,const char* name){ const Prop* p=FindProp(obj,name); return p?p->off:-1; }
 inline uintptr_t Ptr(uintptr_t obj,const char* name){ int o=Off(obj,name); return o<0?0:R<uintptr_t>(obj+o); }
 // Бит-поле bool: адрес байта и маска (FBoolProperty: ByteOffset и ByteMask сразу после FProperty).
 inline bool BoolProp(uintptr_t obj,const char* name,uintptr_t& at,uint8_t& mask){ const Prop* p=FindProp(obj,name); if(!p) return false; at=obj+p->off+R<uint8_t>(p->field+L.PropSize+1); mask=R<uint8_t>(p->field+L.PropSize+2); return mask!=0; }
 inline bool SetBool(uintptr_t obj,const char* name,bool v){ uintptr_t at; uint8_t m; if(!BoolProp(obj,name,at,m)) return false; uint8_t b=R<uint8_t>(at); return Wr<uint8_t>(at,v?(b|m):(b&~m)); }
 inline bool GetBool(uintptr_t obj,const char* name){ uintptr_t at; uint8_t m; return BoolProp(obj,name,at,m) && (R<uint8_t>(at)&m)!=0; }

 // ---- функции UFunction ----
 inline uintptr_t FindFunc(uintptr_t obj,const char* name){ static std::unordered_map<std::string,uintptr_t> c; std::string k=std::to_string(ObjClass(obj))+":"+name; auto it=c.find(k); if(it!=c.end()) return it->second;
  uintptr_t found=0; int d=0; for(uintptr_t cl=ObjClass(obj);cl && d<64 && !found;cl=Super(cl),d++){ int n=0; for(uintptr_t f=R<uintptr_t>(cl+L.StructChildren);f && n<8192;f=R<uintptr_t>(f+L.FieldNext),n++) if(ObjName(f)==name){ found=f; break; } }
  c[k]=found; return found; }
 inline std::vector<Prop> Params(uintptr_t fn){ std::vector<Prop> v; int k=0; for(uintptr_t f=R<uintptr_t>(fn+L.StructChildProps);f && k<64;f=R<uintptr_t>(f+L.FFieldNext),k++) v.push_back(PropInfo(f)); return v; }

 using PEFn=void(__fastcall*)(void*,void*,void*);
 inline PEFn gOrigPE=nullptr;
 inline bool CallRaw(uintptr_t obj,uintptr_t fn,void* buf){ if(!obj||!fn||!gOrigPE) return false; __try{ gOrigPE((void*)obj,(void*)fn,buf); return true; }__except(EXCEPTION_EXECUTE_HANDLER){ return false; } }

 // Вызов функции игры по имени: Call c(obj,"SetHealth"); c.Set<float>("NewHealth",100).Go(); c.Get<bool>("ReturnValue")
 struct Call {
  uintptr_t obj,fn; std::vector<uint8_t> buf;
  Call(uintptr_t o,const char* name):obj(o),fn(o?FindFunc(o,name):0){ buf.assign((fn?R<int>(fn+L.StructPropsSize):0)+64,0); }
  int At(const char* p){ if(!fn) return -1; for(auto& pa:Params(fn)) if(pa.name==p) return pa.off; return -1; }
  template<class T> Call& Set(const char* p,T v){ int o=At(p); if(o>=0) memcpy(buf.data()+o,&v,sizeof(T)); return *this; }
  Call& Vec(const char* p,const double* v){ int o=At(p); if(o>=0) memcpy(buf.data()+o,v,24); return *this; }
  bool Go(){ return fn && CallRaw(obj,fn,buf.data()); }
  template<class T> T Get(const char* p){ T v{}; int o=At(p); if(o>=0) memcpy(&v,buf.data()+o,sizeof(T)); return v; }
 };

 // ---- перехват ProcessEvent: на игровом потоке вызывает core::Pump() ----
 inline DWORD gGameThread=0;
 inline void __fastcall HookPE(void* obj,void* fn,void* params){ if(GetCurrentThreadId()==gGameThread) core::Pump(); gOrigPE(obj,fn,params); }
 inline DWORD FindGameThread(){ DWORD pid=GetCurrentProcessId(); HWND w=nullptr; while((w=FindWindowExW(nullptr,w,nullptr,nullptr))){ DWORD p; DWORD t=GetWindowThreadProcessId(w,&p); if(p==pid && IsWindowVisible(w)) return t; } return 0; }
 // ProcessEventLen — длина пролога ProcessEvent по дизассемблеру (не меньше 14 байт, граница инструкций).
 inline bool HookProcessEvent(){
  for(int i=0;i<600 && !gGameThread;i++){ gGameThread=FindGameThread(); if(!gGameThread) Sleep(500); }
  if(!gGameThread || !O.ProcessEvent || O.ProcessEventLen<14) return false;
  return core::Detour((void*)A(O.ProcessEvent),O.ProcessEventLen,(void*)&HookPE,(void**)&gOrigPE);
 }
}
