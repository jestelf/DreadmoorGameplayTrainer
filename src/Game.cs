using System.Drawing;
using System.Reflection;

[assembly: AssemblyTitle("DREADMOOR Gameplay Trainer")]
[assembly: AssemblyProduct("DREADMOOR Gameplay Trainer")]
[assembly: AssemblyCompany("jestelf")]
[assembly: AssemblyDescription("https://github.com/jestelf/DreadmoorGameplayTrainer")]
[assembly: AssemblyFileVersion("0.6.0.0")]
[assembly: AssemblyVersion("0.6.0.0")]

static class Game {
 public const string AppId="DreadmoorGameplayTrainer";
 public const string Title="DREADMOOR";
 public const string Subtitle="GAMEPLAY TRAINER";
 public const string VersionText="0.6.0  /  Steam build 26547433";
 public const string ProcessName="Dreadmoor-Win64-Shipping";
 public const string BridgeDll="DreadmoorGameplayBridge060.dll";
 public const string Pipe="DreadmoorGameplayBridge060";
 public const uint ExpectedStamp=0x6C466A09, ExpectedImage=0xBA9C000;
 public const string ExpectedSha256="27CA1D90D2914C34DB5142130210D490D6FE5045542B67BF7FEA46791EF6310A";
 public const string VersionHintRu="DREADMOOR Steam x64, сборка 26547433", VersionHintEn="DREADMOOR Steam x64, build 26547433";
 public static readonly bool WindowHookLoader=false,BuildIndependent=true;
 public static readonly bool SaveFeatures=false,RestoreOnReconnect=false;
 public static readonly bool CustomBindings=true;
 public static readonly Color Accent=Color.FromArgb(156,199,151);
 public const string IconLetter="D";
 public static readonly Cheat[] Cheats={
  new Cheat("fuel","Бесконечный бензин","Infinite fuel",
            "Держит бензин лодки на максимуме, включая форсаж.",
            "Keeps the boat's fuel at maximum, including afterburner.", "Ctrl+Num1"),
  new Cheat("hull","Неломаемый корпус","Unbreakable hull",
            "Сразу восстанавливает прочность всех секций корпуса.",
            "Instantly restores the health of every hull sector.", "Ctrl+Num2"),
  new Cheat("instant","Мгновенный улов","Instant catch",
            "Штатная быстрая рыбалка без борьбы и подтягивания. Включи перед забросом.",
            "Uses the game's fast fishing branch to skip fighting and reeling. Enable before casting.", "Ctrl+Num3"),
  new Cheat("reel","Лёгкое подтягивание","Easy reeling",
            "Подтягивание ×3, рост натяжения ×0,35. Обычная мини-игра остаётся.",
            "Triple pull speed and 0.35× tension buildup. Keeps the normal minigame.", "Ctrl+Num4"),
  new Cheat("fight","Лёгкая борьба","Easy fight",
            "Рыба двигается вдвое медленнее и теряет силы в три раза быстрее.",
            "Fish move at half speed and lose stamina three times as fast.", "Ctrl+Num5"),
  new Cheat("noregen","Без восстановления сил","No fish stamina recovery",
            "Отключает обычное восстановление сил и восстановление после провала QTE.",
            "Disables normal stamina recovery and recovery after a failed QTE.", "Ctrl+Num6"),
  new Cheat("god","Бессмертие","God mode",
            "Штатная защита персонажа и водолаза от урона GAS и радиации.",
            "Stock GAS damage and radiation protection for the player and diver.", "Ctrl+Num7"),
  new Cheat("stamina","Бесконечная выносливость","Infinite stamina",
            "Поддерживает выносливость персонажа на максимуме.",
            "Keeps the player's stamina full.", "Ctrl+Num8"),
  new Cheat("boatspeed","Быстрый катер","Fast boat",
            "Скорость ×2, разгон ×1,6 для лодки игрока.",
            "Doubles the player's boat speed and scales acceleration by 1.6.", "Ctrl+Num9"),
  new Cheat("nohit","No Hit · попадания","No Hit · attack events",
            "Отбрасывает событие попадания и реакцию на удар у персонажа.",
            "Drops the player's incoming damage event before hit reaction.", "Ctrl+Num0"),
  new Cheat("perfectblock","Идеальный блок при удержании","Perfect block while held",
            "Гасит событие попадания, пока у персонажа активен штатный блок.",
            "Suppresses incoming damage events while the character's normal block is active.", "Ctrl+Alt+Num1"),
  new Cheat("freecraft","Бесплатный крафт","Free crafting",
            "Закрепи открытый рецепт и нажми Ctrl+Alt+Num6 за верстаком. Работает с пустым столом.",
            "Pin an unlocked recipe and press Ctrl+Alt+Num6 at the workbench. Supports an empty table.", "Ctrl+Alt+Num2"),
  new Cheat("materials","Бесконечные материалы","Infinite materials",
            "Сохраняет материалы при обычном крафте, улучшении корабля и оплате ремонтного инструмента.",
            "Preserves materials at the workbench, during ship upgrades and when paying for the repair tool.", "Ctrl+Alt+Num3"),
  new Cheat("freelarva","Бесплатное кормление личинки","Free fuel larva feeding",
            "Позволяет кормить без мяса. Сохраняет штатную заправку и зачёт задания.",
            "Allows feeding without fish meat and preserves the stock refuel and quest progress.", "Ctrl+Alt+Num4"),
  new Cheat("questcost","Квестовые предметы без списания","Keep quest items",
            "Сюжетные ремонты без нужных ресурсов и без списания. Двери сохраняют ключ.",
            "Story repairs work without the required resources and consume nothing. Doors keep their key.", "Ctrl+Alt+Num5"),
  new Cheat("onehit","Убийство с одного удара","One-hit kill",
            "Урон от ударов игрока поднимается до 99999. Боссы с защитой фаз могут игнорировать.",
            "Raises the player's hit damage to 99999. Protected boss phases may ignore it.", "Ctrl+Alt+Num7"),
  new Cheat("pausetime","Остановить время","Freeze game clock",
            "Штатная пауза игровых часов и неба. Выключение возвращает обычный ход времени.",
            "Stock pause of the game clock and sky. Disabling restores normal time flow.", "Ctrl+Alt+Num8")
 };
 public static readonly Param[] Params={
  new Param("itemcount","Выдача, множитель ×","Item grant multiplier ×",new float[]{1,5,10,50},0,true)
 };
 public static readonly ActionDef[] Actions={
  new ActionDef("Скрафтить закреплённый рецепт","Craft pinned recipe",
                "Команда изготовления отправлена","Crafting requested",
                "act craft_pinned","Ctrl+Alt+Num6"),
  new ActionDef("Сделать день (12:00)","Make it day (12:00)",
                "Время установлено","Time set",
                "act make_day","Ctrl+Alt+Num9"),
  new ActionDef("Сделать ночь (23:00)","Make it night (23:00)",
                "Время установлено","Time set",
                "act make_night","Ctrl+Alt+Num0"),
  new ActionDef("Выдать ингредиенты закреплённого рецепта","Give pinned recipe ingredients",
                "Ингредиенты добавлены","Ingredients added",
                "act give_ingredients","Ctrl+Alt+NumMultiply"),
  new ActionDef("Выдать предмет из закреплённого рецепта","Give pinned recipe item",
                "Предмет добавлен","Item added",
                "act give_output","Ctrl+Alt+NumSubtract")
 };
 public const string HelpRu="Загрузи одиночное сохранение. Включай мгновенный улов перед забросом. " +
  "Лёгкое подтягивание, борьба и восстановление сил настраиваются отдельно. " +
  "Сборка и статическая проверка выполнены. Эффекты в игре ещё проверяются.";
 public const string HelpEn="Load a single-player save. Enable instant catch before casting. " +
  "Easy reeling, easy fight and stamina recovery are independent. " +
  "Build and static checks are complete. Gameplay effects are pending verification.";
}
