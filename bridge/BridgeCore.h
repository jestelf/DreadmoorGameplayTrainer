#pragma once
// Ядро моста: канал команд, очередь игрового потока, реестр функций. Под новую игру не правится.
// Игра (bridge/Game.cpp) реализует три функции ниже и регистрирует свои переключатели, действия и множители.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <functional>
#include <sstream>
#include <string>
#include <vector>
#include <initializer_list>

extern const wchar_t* const BRIDGE_PIPE;   // имя канала, совпадает с Game.Pipe в src/Game.cs

bool Game_CheckVersion();   // true — это та игра и тот движок (не точная сборка: сборку проверяет probe каждой функции)
bool Game_InstallHook();    // ставит перехват, из которого на игровом потоке вызывается core::Pump()
void Game_Register();       // регистрирует функции, действия и множители

namespace core {
 // Переключатель: on/off вызываются один раз при включении и выключении, tick — регулярно, пока включён. Всё — на игровом потоке.
 // probe — самопроверка совместимости с текущей сборкой игры: "" — функция работает, иначе код причины (SC_SIG, SC_BYTES, SC_NAME,
 // SC_LAYOUT, допускается уточнение через двоеточие: "SC_SIG:health"). Вызывается один раз после Game_Register, до перехвата,
 // только читает память. Функция с непустой причиной не включается, оболочка показывает её отключённой.
 // Сбой (исключение или нарушение доступа) в on/tick выключает функцию, вызывает off и помечает её SC_FAULT — остальные работают дальше.
 struct Feature { std::function<void()> on, off, tick; std::function<std::string()> probe; };
 void AddFeature(const std::string& key, Feature f);
 void AddConflict(const std::string& first,const std::string& second);
 // Самоотключение из on/tick: защита увидела, что игра изменилась (байты, тип объекта). Функция выключается (off) и помечается reason.
 void Break(const std::string& key, const std::string& reason);
 std::string Broken(const std::string& key);       // "" — функция исправна
 // Готовность игры для автовключения сохранённых функций ("get ready"): например, игрок загружен и не в меню.
 // Вызывается на игровом потоке. Не задана — игра считается готовой сразу после подключения.
 void SetReady(std::function<bool()> ready);
 // Optional strict gate: nonempty reason rejects enabling and disables active features.
 void SetFeatureGate(std::function<std::string()> gate);
 // Действие: "act <имя> [аргументы]". Возвращает "ok ..." или "err ...".
 void AddAction(const std::string& name, std::function<std::string(std::istringstream&)> fn);
 // Множитель: "mul <имя> <значение>" записывает значение в переменную.
 void AddParam(const std::string& key, float* value);
 // Строка состояния функции (видна в команде state).
 void Status(const std::string& key, const std::string& text);
 bool IsOn(const std::string& key);
 void SetTickInterval(int ms);                    // период tick, по умолчанию 100 мс
 void Pump();                                     // вызывать на игровом потоке каждый кадр
 bool Due();                                      // есть ли у Pump работа сейчас (команда, такт, выключение) — для очень частых перехватов
 uintptr_t Base();                                // база модуля игры

 // Безопасное чтение и запись памяти
 template<class T> bool Rd(uintptr_t a, T& out){ if(a<0x10000) return false; __try{ out=*(T*)a; return true; }__except(EXCEPTION_EXECUTE_HANDLER){ return false; } }
 template<class T> T R(uintptr_t a){ T v{}; Rd(a,v); return v; }
 template<class T> bool Wr(uintptr_t a, T v){ if(a<0x10000) return false; __try{ *(T*)a=v; return true; }__except(EXCEPTION_EXECUTE_HANDLER){ return false; } }
 inline bool Readable(uintptr_t a){ uint8_t b; return Rd(a,b); }

 // Перехват: в начале target ставится абсолютный переход на detour, *original указывает на копию первых len байт + переход назад.
 // len — граница инструкций не меньше 14 байт, без RIP-относительных инструкций (сверить по дизассемблеру, Tools/pe_disasm.py).
 bool Detour(void* target, size_t len, void* detour, void** original);
 // То же с автоматической длиной: пролог разбирается встроенным определителем длины инструкций (типичные push/mov/sub/lea/test).
 // Возвращает false, если в первых 14 байтах встретилась незнакомая или RIP-относительная инструкция — тогда Detour с длиной из дизассемблера.
 bool DetourAuto(void* target, void* detour, void** original);
 int InsnLen(const uint8_t* p);   // длина инструкции x64 или -1, если не распознана
 // Перехват через таблицу виртуальных функций: подменяет запись vtable[index], возвращает исходный указатель (длина пролога не нужна).
 void* HookVTable(void** vtable, int index, void* detour);
 // Перехват через таблицу импорта: в модуле importer (nullptr — exe) подменяет вызовы dll!func. Возвращает исходный адрес или nullptr.
 void* HookIAT(HMODULE importer, const char* dll, const char* func, void* detour);
 // Вернуть запись таблицы импорта (при выключении моста).
 bool UnhookIAT(HMODULE importer, const char* dll, const char* func, void* original);

 // ---- поиск адресов (подходит для любого движка и собственных движков игр) ----
 struct Module { uintptr_t base=0; size_t size=0; };
 Module GetModule(const wchar_t* name=nullptr);   // nullptr — exe игры
 // Сигнатура "48 8B 05 ?? ?? ?? ?? 48 85 C0": первое совпадение в модуле или 0. Сигнатуры переживают обновления лучше, чем RVA.
 uintptr_t Scan(const char* pattern, Module m=GetModule());
 std::vector<uintptr_t> ScanAll(const char* pattern, size_t max, Module m=GetModule());   // все совпадения (до max)
 // Несколько вариантов сигнатуры (текущая сборка, прошлые, более короткая): первый, у которого ровно одно совпадение. 0 — ни одного
 // однозначного: функцию нужно пометить SC_SIG, а не брать первое попавшееся.
 uintptr_t ScanUnique(std::initializer_list<const char*> patterns, Module m=GetModule());
 // Байты по адресу совпадают с шаблоном ("?? " — любой байт). Проверка перед патчем кода: другие байты → SC_BYTES.
 bool Match(uintptr_t at, const char* pattern);
 // Адрес из RIP-относительной инструкции: at — начало инструкции, dispOffset — смещение 4-байтного смещения, len — длина инструкции.
 inline uintptr_t Rip(uintptr_t at, int dispOffset, int len){ int32_t d=0; if(!Rd(at+dispOffset,d)) return 0; return at+len+d; }
 // Цепочка указателей: base → [base+o0] → [..+o1] … ; последнее смещение прибавляется без разыменования.
 uintptr_t Chain(uintptr_t base, std::initializer_list<int> offsets);
}
