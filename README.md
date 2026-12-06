# DREADMOOR Gameplay Trainer 0.6.0

**Русский** · [English](#english)

## Русский

![Интерфейс трейнера](assets/screenshot_ru.png)

Для одиночной Steam-версии DREADMOOR x64, сборка 26547433 (патч от 10.11.2026). Байткод всех 19 точек списания сверен с новой сборкой и не изменился. Запусти игру и загрузи сохранение. Затем открой `DreadmoorGameplayTrainer.exe` из отдельной папки. Все переключатели выключены при запуске.

| Клавиши | Функция |
| --- | --- |
| Ctrl+Num1 | Бесконечный бензин |
| Ctrl+Num2 | Неломаемый корпус, все секции |
| Ctrl+Num3 | Мгновенный улов. Включи перед забросом |
| Ctrl+Num4 | Лёгкое подтягивание |
| Ctrl+Num5 | Лёгкая борьба |
| Ctrl+Num6 | Рыба без восстановления сил |
| Ctrl+Num7 | Бессмертие персонажа и водолаза от урона GAS |
| Ctrl+Num8 | Бесконечная выносливость персонажа |
| Ctrl+Num9 | Быстрый катер, скорость ×2 и разгон ×1,6 |
| Ctrl+Num0 | No Hit для событий попадания, которые обрабатывает GAS |
| Ctrl+Alt+Num1 | Идеальный блок при удержании, защита от тех же попаданий при активном блоке |
| Ctrl+Alt+Num2 | Бесплатный крафт по закреплённому рецепту |
| Ctrl+Alt+Num3 | Бесконечные материалы для крафта, улучшений корабля и оплаты ремонтного инструмента |
| Ctrl+Alt+Num4 | Бесплатное кормление топливной личинки |
| Ctrl+Alt+Num5 | Квестовые предметы без списания |
| Ctrl+Alt+Num6 | Скрафтить закреплённый рецепт |
| Ctrl+Alt+Num7 | Убийство с одного удара |
| Ctrl+Alt+Num8 | Остановить игровое время |
| Ctrl+Alt+Num9 | Сделать день (12:00) |
| Ctrl+Alt+Num0 | Сделать ночь (23:00) |
| Ctrl+Alt+Num* | Выдать ингредиенты закреплённого рецепта |
| Ctrl+Alt+Num- | Выдать предмет из закреплённого рецепта |

Для бесплатного крафта включи режим, открой верстак, закрепи открытый рецепт в книге и нажми Ctrl+Alt+Num6. Оставь стол пустым, если ингредиентов нет. Личинку корми штатной кнопкой взаимодействия. Квестовый режим сохраняет предметы при открытии дверей и в поддерживаемых сюжетных взаимодействиях. Сюжетные ремонты работают и без предметов (0.3.2), двери требуют ключ в инвентаре.

Лёгкое подтягивание, лёгкую борьбу и отключение восстановления можно включать независимо или вместе. Чтобы проверить мини-игру, выключи мгновенный улов.

Новая сборка загружает DLL-мост из EXE в процесс игры. Установка в Steam-папку не нужна. Закрытие трейнера отправляет выключение функций. Мост остаётся загруженным до выхода из игры. Выносливость после выключения снова расходуется штатно с текущего значения. No Hit работает на этапе события `GAS.Event.Damage`. Покрытие прямых эффектов и сценарной смерти остаётся непроверенным.

**Проверка.** Точки списания сверены статически на Steam 26547433. Игровые эффекты 0.6.0 и совместимость с более новыми сборками не подтверждены. Антивирус может пометить загрузку встроенного моста. SHA-256 опубликован в релизе.

## English

![Trainer interface](assets/screenshot_en.png)

For single-player DREADMOOR x64, Steam build 26547433 (10 Nov 2026 patch). All 19 cost sites were re-checked against the new bytecode and are unchanged. Start the game and load a save, then run `DreadmoorGameplayTrainer.exe` from a separate folder. All switches start disabled.

| Shortcut | Feature |
| --- | --- |
| Ctrl+Num1 | Infinite fuel |
| Ctrl+Num2 | Unbreakable hull, all sectors |
| Ctrl+Num3 | Instant catch. Enable before casting |
| Ctrl+Num4 | Easy reeling |
| Ctrl+Num5 | Easy fight |
| Ctrl+Num6 | No fish stamina recovery |
| Ctrl+Num7 | GAS god mode for player and diver |
| Ctrl+Num8 | Infinite player stamina |
| Ctrl+Num9 | Fast boat, 2× speed and 1.6× acceleration |
| Ctrl+Num0 | No Hit for incoming GAS damage events |
| Ctrl+Alt+Num1 | Perfect block while held, for the same incoming events while block is active |
| Ctrl+Alt+Num2 | Free crafting from the pinned recipe |
| Ctrl+Alt+Num3 | Infinite materials for crafting, ship upgrades and repair tool payments |
| Ctrl+Alt+Num4 | Free fuel larva feeding |
| Ctrl+Alt+Num5 | Keep quest items |
| Ctrl+Alt+Num6 | Craft pinned recipe |
| Ctrl+Alt+Num7 | One-hit kill |
| Ctrl+Alt+Num8 | Freeze game clock |
| Ctrl+Alt+Num9 | Make it day (12:00) |
| Ctrl+Alt+Num0 | Make it night (23:00) |
| Ctrl+Alt+Num* | Give pinned recipe ingredients |
| Ctrl+Alt+Num- | Give pinned recipe item |

For free crafting, enable the switch, open the workbench, pin an unlocked recipe in the book and press Ctrl+Alt+Num6. The table can be empty. Use the regular interact button to feed the larva. The quest switch preserves required items when unlocking doors and during supported story interactions. Story repairs also work without the items (0.3.2); doors still need the key in the inventory.

Easy reeling, easy fight and no recovery can be enabled independently or together. Disable instant catch when testing the minigame.

The EXE loads an embedded DLL bridge into the game process. It requires no installation in the Steam folder. Closing the trainer turns off the features. The bridge remains loaded until the game exits. Player stamina resumes normal consumption from its current value. No Hit filters `GAS.Event.Damage`. Coverage of direct effects and scripted deaths is unverified.

**Verification.** Cost sites were checked statically against Steam build 26547433. Gameplay effects of 0.6.0 and compatibility with newer builds have not been verified. Loading the embedded bridge may trigger antivirus alerts. The release includes SHA-256 checksums.

## Выдача предметов / Item grant

RU: Закрепи рецепт в книге крафта. Ctrl+Alt+Num* выдаёт ингредиенты, Ctrl+Alt+Num- — предмет из рецепта. Множитель количества ×1, ×5, ×10, ×50. Открывать верстак для выдачи не нужно.

EN: Pin a recipe in the crafting book. Ctrl+Alt+Num* grants its ingredients, and Ctrl+Alt+Num- grants its result. The quantity multiplier supports ×1, ×5, ×10 and ×50. Item grants do not need an open workbench.

## Сборка / Build

MSVC x64 (Visual Studio Build Tools) · .NET Framework compiler · PowerShell.

```powershell
.\build.ps1 -VcVars 'C:\Path\To\vcvars64.bat'
```

Результат / Output: `dist/DreadmoorGameplayTrainer.exe`. [MIT](LICENSE).
