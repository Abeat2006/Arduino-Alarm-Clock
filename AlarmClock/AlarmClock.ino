#include <LiquidCrystal.h>
#include <RTClib.h>
#include <EEPROM.h>

// ---------- Pins ----------
const int LCD_RS = 12, LCD_E = 11, LCD_D4 = 5, LCD_D5 = 4, LCD_D6 = 3, LCD_D7 = 2;
const int BUZZER_PIN = 8;
const int SET_PIN = 22, ADJUST_PIN = 23, SNOOZE_PIN = 24;

// ---------- Timing ----------
const unsigned long DEBOUNCE_MS     = 30;    // ignore bounces shorter than this
const unsigned long HOLD_OFF_MS     = 2000;  // hold SET this long to turn alarm off
const unsigned long REPEAT_DELAY_MS = 600;   // hold ADJUST this long to start auto-repeat
const unsigned long REPEAT_RATE_MS  = 150;   // auto-repeat speed
const unsigned long BEEP_INTERVAL   = 200;   // beep on/off time
const unsigned long BLINK_MS        = 400;   // blink rate while setting
const uint32_t SNOOZE_SECONDS   = 9UL * 60;  // snooze length
const uint32_t MAX_RING_SECONDS = 10UL * 60; // safety: stop ringing after 10 min

// ---------- EEPROM (alarm settings survive power loss) ----------
const int EE_MAGIC = 0, EE_HOUR = 1, EE_MIN = 2, EE_ENABLED = 3;
const byte MAGIC = 0xA5;

LiquidCrystal lcd(LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7);
RTC_DS3231 rtc;
const char* DAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// ---------- State machine ----------
enum State { NORMAL, SET_HOUR, SET_MINUTE, RINGING, SNOOZING };
State state = NORMAL;

int alarmHour = 7, alarmMinute = 0;   // 24-hour; defaults if nothing saved
bool alarmEnabled = true;
int editHour, editMinute;             // working copy while setting

uint32_t ringStartUnix = 0, snoozeUntilUnix = 0;

bool redraw = true;
int lastSecond = -1;
bool blinkOn = true;
unsigned long lastBlink = 0;
bool beepOn = false;
unsigned long lastBeepToggle = 0;

// ---------- Buttons (debounced) ----------
struct Button {
  int pin;
  int stable;               // debounced state (HIGH = released, LOW = pressed)
  int lastReading;
  unsigned long lastChange;
  unsigned long pressStart;
  unsigned long lastRepeat;
  bool pressed;             // true for exactly one loop when a press begins
};

Button setBtn    = {SET_PIN,    HIGH, HIGH, 0, 0, 0, false};
Button adjustBtn = {ADJUST_PIN, HIGH, HIGH, 0, 0, 0, false};
Button snoozeBtn = {SNOOZE_PIN, HIGH, HIGH, 0, 0, 0, false};

void updateButton(Button &b) {
  b.pressed = false;
  int r = digitalRead(b.pin);
  unsigned long t = millis();

  if (r != b.lastReading) {          // pin changed: restart the settle timer
    b.lastReading = r;
    b.lastChange = t;
  }
  if (t - b.lastChange >= DEBOUNCE_MS && r != b.stable) {   // stayed changed long enough
    b.stable = r;
    if (b.stable == LOW) {
      b.pressed = true;
      b.pressStart = t;
      b.lastRepeat = t;
    }
  }
}

bool isHeld(Button &b, unsigned long ms) {
  return b.stable == LOW && millis() - b.pressStart >= ms;
}

// True on a press, then repeatedly while held (for fast-scrolling minutes)
bool adjustTick(Button &b) {
  if (b.pressed) return true;
  unsigned long t = millis();
  if (b.stable == LOW && t - b.pressStart >= REPEAT_DELAY_MS && t - b.lastRepeat >= REPEAT_RATE_MS) {
    b.lastRepeat = t;
    return true;
  }
  return false;
}

// ---------- Helpers ----------
void lcdTwoDigits(int n) {
  if (n < 10) lcd.print('0');
  lcd.print(n);
}

void changeState(State s) {
  state = s;
  lcd.clear();
  redraw = true;
}

void loadAlarm() {
  if (EEPROM.read(EE_MAGIC) == MAGIC) {
    int h = EEPROM.read(EE_HOUR), m = EEPROM.read(EE_MIN);
    if (h < 24 && m < 60) {
      alarmHour = h;
      alarmMinute = m;
      alarmEnabled = EEPROM.read(EE_ENABLED);
    }
  }
}

void saveAlarm() {
  EEPROM.update(EE_MAGIC, MAGIC);
  EEPROM.update(EE_HOUR, alarmHour);
  EEPROM.update(EE_MIN, alarmMinute);
  EEPROM.update(EE_ENABLED, alarmEnabled);
}

// ---------- Setup ----------
void setup() {
  lcd.begin(16, 2);
  pinMode(SET_PIN, INPUT_PULLUP);
  pinMode(ADJUST_PIN, INPUT_PULLUP);
  pinMode(SNOOZE_PIN, INPUT_PULLUP);

  if (!rtc.begin()) {
    lcd.print("RTC not found");
    while (1);
  }
  if (rtc.lostPower()) {
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  //rtc.adjust(DateTime(F(__DATE__), F(__TIME__))); (In case board needs hard time reset)

  loadAlarm();
}

// ---------- Main loop ----------
void loop() {
  updateButton(setBtn);
  updateButton(adjustBtn);
  updateButton(snoozeBtn);

  DateTime now = rtc.now();
  bool newSecond = (now.second() != lastSecond);
  if (newSecond) {
    lastSecond = now.second();
    redraw = true;
  }

  switch (state) {
    case NORMAL:
      if (setBtn.pressed) {
        editHour = alarmHour;
        editMinute = alarmMinute;
        changeState(SET_HOUR);
      } else if (adjustBtn.pressed) {
        alarmEnabled = !alarmEnabled;
        saveAlarm();
        redraw = true;
      } else if (newSecond && alarmEnabled && now.hour() == alarmHour &&
                 now.minute() == alarmMinute && now.second() == 0) {
        ringStartUnix = now.unixtime();
        changeState(RINGING);
      }
      break;

    case SET_HOUR:
      if (setBtn.pressed) {
        changeState(SET_MINUTE);
      } else if (adjustTick(adjustBtn)) {
        editHour = (editHour + 1) % 24;
        redraw = true;
      }
      break;

    case SET_MINUTE:
      if (setBtn.pressed) {
        alarmHour = editHour;
        alarmMinute = editMinute;
        alarmEnabled = true;
        saveAlarm();
        changeState(NORMAL);
      } else if (adjustTick(adjustBtn)) {
        editMinute = (editMinute + 1) % 60;
        redraw = true;
      }
      break;

    case RINGING:
      if (isHeld(setBtn, HOLD_OFF_MS)) {
        changeState(NORMAL);                       // off until tomorrow
      } else if (snoozeBtn.pressed) {
        snoozeUntilUnix = now.unixtime() + SNOOZE_SECONDS;
        changeState(SNOOZING);
      } else if (now.unixtime() - ringStartUnix >= MAX_RING_SECONDS) {
        changeState(NORMAL);                       // safety timeout
      }
      break;

    case SNOOZING:
      if (adjustBtn.pressed) {
        changeState(NORMAL);                       // cancel snooze
      } else if (now.unixtime() >= snoozeUntilUnix) {
        ringStartUnix = now.unixtime();
        changeState(RINGING);
      }
      break;
  }

  // Blink timer for the setting screens
  if ((state == SET_HOUR || state == SET_MINUTE) && millis() - lastBlink >= BLINK_MS) {
    lastBlink = millis();
    blinkOn = !blinkOn;
    redraw = true;
  }

  if (redraw) {
    redraw = false;
    drawScreen(now);
  }

  updateBuzzer();
}

// ---------- Display ----------
void drawClock(DateTime now) {
  lcd.setCursor(0, 0);
  lcd.print(DAYS[now.dayOfTheWeek()]);
  lcd.print(' ');
  lcdTwoDigits(now.month());
  lcd.print('/');
  lcdTwoDigits(now.day());
  lcd.print('/');
  lcd.print(now.year());

  lcd.setCursor(0, 1);
  int h = now.twelveHour();
  if (h < 10) lcd.print(' ');
  lcd.print(h);
  lcd.print(':');
  lcdTwoDigits(now.minute());
  lcd.print(':');
  lcdTwoDigits(now.second());
  lcd.print(now.isPM() ? " PM" : " AM");
}

void drawAlarmTime(int h24, int m, bool hideHour, bool hideMin) {
  int h12 = h24 % 12;
  if (h12 == 0) h12 = 12;

  if (hideHour) lcd.print("  ");
  else {
    if (h12 < 10) lcd.print(' ');
    lcd.print(h12);
  }
  lcd.print(':');
  if (hideMin) lcd.print("  ");
  else lcdTwoDigits(m);
  lcd.print(h24 >= 12 ? " PM" : " AM");
}

void drawScreen(DateTime now) {
  switch (state) {
    case NORMAL:
    case SNOOZING:
      drawClock(now);
      lcd.setCursor(14, 1);
      if (state == SNOOZING) lcd.print("zZ");
      else lcd.print(alarmEnabled ? "AL" : "  ");
      break;

    case SET_HOUR:
    case SET_MINUTE:
      lcd.setCursor(0, 0);
      lcd.print("Set alarm:");
      lcd.setCursor(3, 1);
      drawAlarmTime(editHour, editMinute,
                    state == SET_HOUR && !blinkOn,
                    state == SET_MINUTE && !blinkOn);
      break;

    case RINGING:
      lcd.setCursor(4, 0);
      lcd.print("WAKE UP!");
      lcd.setCursor(1, 1);
      lcd.print("Hold SET: off");
      break;
  }
}

// ---------- Buzzer ----------
void updateBuzzer() {
  if (state != RINGING) {
    if (beepOn) {
      noTone(BUZZER_PIN);
      beepOn = false;
    }
    return;
  }
  unsigned long t = millis();
  if (t - lastBeepToggle >= BEEP_INTERVAL) {
    lastBeepToggle = t;
    beepOn = !beepOn;
    if (beepOn) tone(BUZZER_PIN, 2000);
    else noTone(BUZZER_PIN);
  }
}