# Mini projekt: OLED + potenciométer + gomb (NUCLEO-F446ZE)

## Mit csinál?
A panel potenciométerét az ADC méri, az értéket az OLED kijelző mutatja.
A Nucleo kék **USER (B1)** gombjával három kijelzési mód között lehet váltani:

1. **ADC érték**: nyers 12 bites érték (0..4095) nagy betűkkel
2. **Feszültség**: a mért feszültség voltban és mV-ban (3,3 V referencia)
3. **Sávdiagram**: vízszintes sáv és százalék

Ráadásként a panel 4 LED-je (HMI_LED_1..4) szintjelzőként világít a poti állásától függően.

## Felhasznált perifériák (modulok)
| Modul | Periféria | Láb | Megjegyzés |
|---|---|---|---|
| OLED kijelző (SSD1306, 128x64) | I2C2 | PF0 = SDA, PF1 = SCL | cím: 0x3C, driver a lecture_9_OLED projektből |
| Potenciométer | ADC1, 10. csatorna | PC0 (HMI_POT) | 12 bit, megszakításos konverzió |
| Gomb | EXTI13 megszakítás | PC13 (USER_Btn, B1) | felfutó él, 200 ms szoftveres pergésmentesítés |
| LED szintjelző | GPIO kimenet | PD7, PD6, PD5, PD4 | HMI_LED_1..4 |

## Működés (programfolyamat)
- `main()` a főciklusban 100 ms-onként:
  1. elindít egy ADC konverziót megszakítással (`HAL_ADC_Start_IT`)
  2. kiolvassa a legutóbbi mért értéket és az aktuális módot
  3. kirajzolja a képernyőt a módnak megfelelően, majd `OLED_UpdateScreen()`
  4. beállítja a LED-eket
- `HAL_ADC_ConvCpltCallback()`: a konverzió végén beolvassa az értéket, és egyszerű szűrést végez
  (új érték = 3/4 régi + 1/4 új minta), így nem ugrál a kijelzés.
- `HAL_GPIO_EXTI_Callback()`: B1 megnyomásakor a következő módra lép. Ha 200 ms-on belül újabb
  megszakítás jön (pergés), azt figyelmen kívül hagyja.
- A megszakításban írt változók `volatile`-ként vannak deklarálva.

## Beállítások (.ioc)
A projekt a `lecture_11_ADC_interrupt_Nucleo_F446` konfigurációjából indul (OLED + ADC + EXTI már be van állítva),
az OLED driver a `lecture_9_OLED_Nucleo_F446` projektből származik.
- ADC1: IN10, 12 bit, single conversion, software start, `ADC global interrupt` engedélyezve
- I2C2: standard mode
- PC13: GPIO_EXTI13, rising edge, `EXTI line[15:10] interrupts` engedélyezve
- Órajel: HSE bypass (8 MHz) → PLL → 168 MHz

## Fordítás, futtatás
1. STM32CubeIDE: **File → Import → General → Existing Projects into Workspace**, és válaszd ki ezt a mappát.
2. Build (kalapács), majd Run/Debug a Nucleo-n.
3. Tekerd a potit, nyomd a kék B1 gombot a módváltáshoz.
