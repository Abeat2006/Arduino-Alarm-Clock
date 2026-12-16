# Arduino Alarm Clock

A standalone alarm clock built on an Arduino Mega 2560 with a DS3231 real-time clock, a 16×2 character LCD, a passive buzzer, and three pushbuttons. It shows the day, date, and 12-hour time, has a button-set alarm that repeats daily, and supports snooze and hold-to-dismiss. Timekeeping survives power loss with a coin-cell backup, and alarm settings persist in EEPROM.

![Alarm clock build](photos/build.jpg)

## Features

- Live day, date, and time display (12-hour, AM/PM)
- Alarm set entirely from the buttons, with blinking field editing and press-and-hold auto-repeat
- Daily repeating alarm with on/off toggle
- 9-minute snooze; hold SET for 2 s to dismiss (deliberately hard to do half-asleep)
- 10-minute safety timeout if the alarm is never acknowledged
- Battery-backed timekeeping (DS3231, ±2 ppm, temperature-compensated)
- Alarm settings stored in EEPROM, so they survive unplugging
- Fully non-blocking firmware: no `delay()` in the main loop

## Hardware

| Part | Notes |
|---|---|
| Arduino Mega 2560 (Elegoo) | Microcontroller |
| DS3231 RTC module (ZS-042) | I²C, address `0x68`; onboard 24C32 EEPROM at `0x57` |
| CR2032 coin cell | RTC backup power (see charging-circuit mod below) |
| LCD1602 (HD44780, parallel) | Driven in 4-bit mode |
| 10 kΩ trimpot | LCD contrast |
| Passive buzzer (~15 Ω coil) | Driven with `tone()` |
| 3 tactile pushbuttons | SET, ADJUST, SNOOZE |
| Resistors | 330 Ω (buzzer), 220 Ω (LCD backlight) |

## Wiring

### LCD1602

| LCD pin | Connects to |
|---|---|
| VSS | GND |
| VDD | +5 V |
| V0 | Trimpot wiper (ends to +5 V and GND) |
| RS | D12 |
| RW | GND (write-only) |
| E | D11 |
| D4 / D5 / D6 / D7 | D5 / D4 / D3 / D2 |
| A (backlight +) | +5 V through 220 Ω |
| K (backlight −) | GND |

### DS3231 (ZS-042)

| RTC pin | Connects to |
|---|---|
| VCC | +5 V |
| GND | GND |
| SDA | D20 (SDA) |
| SCL | D21 (SCL) |

### Buzzer and buttons

| Part | Connection |
|---|---|
| Buzzer | D8 → 330 Ω → buzzer → GND |
| SET button | D22 → button → GND |
| ADJUST button | D23 → button → GND |
| SNOOZE button | D24 → button → GND |

Buttons use the ATmega2560's internal pull-ups (`INPUT_PULLUP`), so they are active-low: released reads HIGH, pressed reads LOW.

## Controls

| State | SET | ADJUST | SNOOZE |
|---|---|---|---|
| Normal (clock) | Start setting alarm | Toggle alarm on/off | — |
| Set hour | Go to minutes | Hour +1 (hold to repeat) | — |
| Set minute | Save and exit | Minute +1 (hold to repeat) | — |
| Ringing | Hold 2 s: off until tomorrow | — | Snooze 9 min |
| Snoozing | — | Cancel snooze | — |

The display shows `AL` when the alarm is armed and `zZ` while snoozing.

## How it works

**Timekeeping.** The DS3231 counts time on its own using a temperature-compensated 32.768 kHz crystal (2¹⁵ Hz, divided down to a 1 Hz tick). The Arduino reads the time registers over I²C once per loop and only redraws the LCD when the second changes. If the RTC's oscillator-stop flag is set (power was lost with no battery), the firmware sets the time from the compile timestamp.

**State machine.** The clock is always in exactly one of five states (`NORMAL`, `SET_HOUR`, `SET_MINUTE`, `RINGING`, `SNOOZING`). A single `switch` in `loop()` decides what each button does in the current state and when to transition.

**Non-blocking timing.** All timing (beep pattern, blinking, debounce, hold detection, auto-repeat) uses `millis()` timestamps instead of `delay()`, so the display keeps updating and buttons stay responsive while the alarm sounds.

**Debouncing.** A button's reading only counts once it has stayed stable for 30 ms. Each press generates exactly one event.

## Design notes and problems solved

**Buzzer current limiting.** The passive buzzer measured 15.3 Ω. Driven directly from a 5 V pin it would draw about 330 mA, far beyond the ATmega2560's 20 mA recommended per-pin limit (40 mA absolute max). A 330 Ω series resistor limits it to 5 / 345.3 ≈ 14.5 mA. The next-lower standard value, 220 Ω, would give 21.2 mA, so I rounded up.

**LCD backlight.** The backlight is an LED (V_f ≈ 3.0 V). With 220 Ω: (5 − 3.0) / 220 ≈ 9.1 mA.

**Contrast trimpot short.** On first power-up the board lost power when the contrast knob was turned. The trimpot's wiper and one end had been wired to opposite rails, so turning the knob toward that end shorted 5 V to GND through nearly 0 Ω, and the Arduino's polyfuse tripped. Fixed by putting the wiper on V0 only, then verifying about 10 kΩ between the rails at every knob position before reconnecting power.

**ZS-042 charging circuit.** This RTC module includes a trickle-charge path (VCC → diode → 1 kΩ resistor → battery) intended for a rechargeable LIR2032. With a non-rechargeable CR2032 it would push about (4.3 − 3.0) / 1 kΩ ≈ 1.3 mA backwards into a primary lithium cell, which can cause swelling or leakage. I removed the charging resistor and confirmed an open circuit across its pads before installing the CR2032.

**Time lost on power cycle.** Before the coin cell was installed, every unplug stopped the RTC oscillator. On the next boot the firmware reset the time to the (stale) compile timestamp. The battery backup fixed this permanently.

## Building it

1. Install the Arduino IDE and the **RTClib** library (by Adafruit) from the Library Manager.
2. Wire everything as above.
3. Open `AlarmClock/AlarmClock.ino`, select **Arduino Mega or Mega 2560**, and upload.
4. On first upload with a fresh RTC, the time is set automatically from your computer's clock.
5. Turn the trimpot until the text is crisp.

## Possible next steps

- Button-based "set clock" mode (no computer needed to correct the time)
- Use the DS3231's hardware alarm and SQW interrupt pin instead of polling
- Automatic daylight-saving adjustment
- Move from breadboard to a soldered perfboard and enclosure
