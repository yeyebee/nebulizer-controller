#include <Arduino.h>
/*
  네뷸라이저 컨트롤러 - Arduino Nano
  DFPlayer Mini + 2채널 릴레이 + NTC + 1602 LCD(I2C) + RGB 모듈 + 팬 + 조명

  SD카드 구조:  /mp3/0001.mp3  "분무를 시작합니다."
                /mp3/0002.mp3  "분무를 종료합니다."
                /mp3/0003.mp3  "예열을 시작합니다."

  라이브러리: DFRobotDFPlayerMini, LiquidCrystal_I2C

  배선
  -----------------------------------------------
  버튼 타이머1 : D2 ── 버튼 ── GND   (내부 풀업)
  버튼 타이머2 : D3 ── 버튼 ── GND
  버튼 연속    : D5 ── 버튼 ── GND
  버튼 종료    : D6 ── 버튼 ── GND
  DFPlayer TX  -> D10            DFPlayer RX <- 1kΩ <- D11
  DFPlayer BUSY-> D4             DFPlayer VCC/GND -> 5V/GND
  RGB 모듈     : B=D7, G=D8, R=D9  (공통 애노드면 LED_COMMON_ANODE 1)
  팬           : D12 (HIGH = ON, MOSFET/트랜지스터 경유 - 핀에 직접 연결 금지)
  NTC          : 5V ── NTC ──┬── A0            (NTC_ON_HIGH_SIDE 1)
                             └── 9.1kΩ ── GND
                 반대(5V ─ 9.1kΩ ─ A0 ─ NTC ─ GND)면 NTC_ON_HIGH_SIDE 0
  릴레이 1     : A1
  릴레이 2     : A2
  조명         : A3 (HIGH = ON, MOSFET/트랜지스터 경유)
  1602 LCD     : SDA=A4, SCL=A5 (I2C 백팩, 주소 0x27 / 안 나오면 0x3F)
  D13          : 미사용 (부팅 시 깜빡이는 핀이라 출력에 쓰지 않음)
  -----------------------------------------------

  동작
    대기(IDLE)      : RGB 흰색. LCD에 타이머1/타이머2 시간과 온도 상태(HOT/COLD)
                      DFPlayer 미연결이면 첫 줄에 "DFERR" 추가 표시
    타이머1/타이머2 : 누르는 즉시 시퀀스 시작 (시간은 TIMER1_SEC / TIMER2_SEC)
    연속            : 같은 시퀀스, 분무 시간 제한 없음 (종료 버튼으로만 끝남)
    종료            : 어느 단계에서든 즉시 종료 → 0002 → 대기
    동작 중에는 타이머1/타이머2/연속 버튼 무시

  LCD 온도 표시 (숫자 대신 목표 온도 기준으로만. 숫자는 시리얼 [NTC] 줄 참고)
    HOT  : 130도 이상 또는 측정 범위 초과        COLD : 130도 미만
    예열 중 둘째 줄: "HEATING." → "HEATING.." → "HEATING..." 순환

  시퀀스
    1) 온도 < 130도 : RGB 빨강, 0003 "예열을 시작합니다.", 팬 ON, 릴레이 1·2 ON
                      → 130도 도달 + 안내 음성 끝 → 2)
       온도 >= 130도 또는 측정 범위 초과: 예열 생략, 팬 ON, 릴레이 1·2 ON → 2)
    2) RGB 초록, 0001 "분무를 시작합니다.", 조명 ON
       → 안내 음성이 끝나면 타이머 시작
    3) 타이머 완료(또는 종료 버튼) → 0002 "분무를 종료합니다."
       → 릴레이 1·2/조명/팬 OFF → 대기

  출력
    릴레이 1, 2 : 시퀀스 시작(예열) ~ 종료 (둘 다 동시에 ON/OFF)
    팬          : 시퀀스 시작(예열) ~ 종료
    조명        : 분무 안내 시작 ~ 종료

  보호 (RGB 빨강 깜빡임 + LCD "ERROR", 모든 출력 OFF, 종료 버튼으로 해제)
    예열 중 NTC 단선, 예열 PREHEAT_TIMEOUT_SEC 초과
    ※ 130도에 도달한 뒤(분무 안내, 타이머 진행 중)에는 온도값을 참조하지
      않으므로 온도가 얼마든 멈추지 않음

  센서값이 측정 범위 밖일 때
    뜨거운 쪽 : 단락은 없다고 가정하고 "온도 초과"로 간주 → 130도 이상과 똑같이 취급
                LCD 온도 자리에 "HOT". 첫 시작이든 재시작이든 예열 없이 바로 분무
    차가운 쪽 : 단선. LCD "NTC ERROR", 버튼을 눌러도 시작하지 않음 (대기 유지)

  DFPlayer 연결 실패 (모듈 무응답, SD 카드 없음)
    멈추지 않고 안내 음성 없이 동작. LCD 대기 화면에 "DFERR" 표시
    대기 중 DF_RETRY_MS(10초)마다 리셋 명령을 보내 재연결 시도 → 응답이 오면 자동 복구
    동작 중에 끊긴 경우(SD 제거, 안내 재생에 응답 없음)도 같은 방식으로 재시도

  시리얼(115200, Newline) 명령
    a : 타이머1     b : 타이머2     c : 연속     d : 종료   (버튼 4개와 동일)
    i : 상태          숫자 n : /mp3/000n.mp3 재생 (테스트)
    + / - : 볼륨      v숫자 : 볼륨 지정 (0~30)
  시리얼 자동 출력
    NTC_REPORT_MS(5초)마다 "[NTC] 온도 (ADC 원시값)"
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SoftwareSerial.h>
#include <DFRobotDFPlayerMini.h>

// ---------------- 핀 ----------------
#define PIN_BTN_T1      2
#define PIN_BTN_T2      3
#define PIN_BUSY        4
#define PIN_BTN_CONT    5
#define PIN_BTN_STOP    6
#define PIN_LED_B       7
#define PIN_LED_G       8
#define PIN_LED_R       9
#define PIN_DF_RX       10
#define PIN_DF_TX       11
#define PIN_FAN         12
#define PIN_NTC         A0
#define PIN_RELAY1      A1
#define PIN_RELAY2      A2
#define PIN_LIGHT       A3
// A4 = SDA, A5 = SCL (LCD)

// ---------------- 설정 ----------------
#define TIMER1_SEC           60        // 타이머1 분무 시간(초)
#define TIMER2_SEC           120       // 타이머2 분무 시간(초)

#define TEMP_TARGET_C        130.0f    // 예열 완료(분무 시작) 온도
#define PREHEAT_TIMEOUT_SEC  600UL     // 이 시간 안에 목표 온도 미도달 시 오류

// NTC 분압 방향 (가열했는데 온도가 내려가면 이 값을 반대로)
//   1: 5V ─ NTC ─ A0 ─ 고정저항 ─ GND   → 뜨거워질수록 ADC 값 증가
//   0: 5V ─ 고정저항 ─ A0 ─ NTC ─ GND   → 뜨거워질수록 ADC 값 감소
#define NTC_ON_HIGH_SIDE     1
#define NTC_R25              10000.0f  // 25도 저항값
#define NTC_BETA             3950.0f   // B 상수
#define NTC_R_SERIES         9100.0f   // 직렬 고정 저항 (9.1kΩ)
#define NTC_ADC_MIN          8         // 범위 밖: 차가운 쪽 = 단선, 뜨거운 쪽 = 온도 초과로 간주
#define NTC_ADC_MAX          1015
#define NTC_REPORT_MS        5000UL    // NTC 값 시리얼 출력 주기(ms)

#define LED_COMMON_ANODE     0         // 공통 애노드 RGB면 1
#define RELAY_ACTIVE_LOW     1         // LOW = ON 릴레이 모듈이면 1, HIGH = ON이면 0
#define LCD_ADDR             0x27      // 화면이 안 나오면 0x3F

#define TRACK_MIST_START     1         // "분무를 시작합니다."
#define TRACK_MIST_STOP      2         // "분무를 종료합니다."
#define TRACK_PREHEAT        3         // "예열을 시작합니다."
#define ANNOUNCE_TIMEOUT     8000UL    // 안내 재생 끝 감지 실패 시 최대 대기(ms)
#define DF_RETRY_MS          10000UL   // DFPlayer 미연결 시 재연결 시도 주기(ms). 모듈 부팅 시간(1~3초)보다 길어야 함
#define DEBOUNCE_MS          50

enum LedColor  { OFF, RED, GREEN, BLUE, WHITE };
enum RunMode   { MODE_T1, MODE_T2, MODE_CONT };
// MIST_ANN: "분무를 시작합니다." 재생 중 (끝나면 MIST)
enum RunState  { IDLE, PREHEAT, MIST_ANN, MIST, FAULT };
enum FaultCode { FAULT_NONE, FAULT_SENSOR, FAULT_PREHEAT };

SoftwareSerial dfSerial(PIN_DF_RX, PIN_DF_TX);
DFRobotDFPlayerMini df;
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);

int volume = 30;

// DFPlayer 사용 가능 여부. false면 안내 음성을 생략하고 대기 중에 주기적으로 재연결 시도
bool          dfReady      = false;
unsigned long dfRetryMs    = 0;       // 마지막 연결 시도 시각

// ---------------- 상태 ----------------
RunState      state        = IDLE;
RunMode       runMode      = MODE_T1;
FaultCode     fault        = FAULT_NONE;
unsigned long stateStartMs = 0;
unsigned long lastReportMs = 0;

bool          preheated    = false;   // 예열 중 목표 온도에 한 번이라도 도달

float         tempC        = 0;
bool          tempValid    = false;
bool          tempHot      = false;   // 무효일 때: 뜨거운 쪽으로 범위를 넘음 = 온도 초과 (단락은 없다고 가정)
uint16_t      ntcAdc       = 0;       // 마지막 ADC 원시값 (0~1023)

// 안내 음성 재생 추적
bool          annDone      = true;
bool          annBusySeen  = false;
unsigned long annStartMs   = 0;

// ---------------- 버튼 ----------------
struct Button {
  uint8_t pin;
  bool lastRead;
  bool stable;
  unsigned long changedAt;
};
Button btnT1   = {PIN_BTN_T1,   HIGH, HIGH, 0};
Button btnT2   = {PIN_BTN_T2,   HIGH, HIGH, 0};
Button btnCont = {PIN_BTN_CONT, HIGH, HIGH, 0};
Button btnStop = {PIN_BTN_STOP, HIGH, HIGH, 0};

// ---------------- 함수 선언 ----------------
bool pressed(Button& b);
bool isRunning();
bool tempReached();
bool sensorOpen();
unsigned long mistMs();
void runStart(RunMode mode, const __FlashStringHelper* src);
void runStop(const __FlashStringHelper* reason);
void startMistAnnounce();
void startMist();
void enterFault(FaultCode f);
void announce(int track);
void updateAnnounce();
void dfSendRaw(uint8_t cmd, uint16_t param);
void dfOnline();
void dfLost(const __FlashStringHelper* why);
void updateDf();
void updateTemp(bool force);
void reportNtc();
void updateRun();
void updateOutputs();
void updateLed();
void updateLcd();
void setRelay(uint8_t pin, bool on);
void setLed(LedColor c);
void lcdLine(uint8_t row, const char* text);
const char* modeName(RunMode m);
void printMode(RunMode m);
void printFault(FaultCode f);
void printTemp();
void playTrack(int n);
void handleCommand(String cmd);
void printStatus();
void printDetail(uint8_t type, int value);

// ======================================================
void setup() {
  // 출력은 가장 먼저 OFF 레벨로 (레벨을 먼저 쓰고 OUTPUT 전환 → 릴레이 튐 방지)
  setRelay(PIN_RELAY1, false);  pinMode(PIN_RELAY1, OUTPUT);
  setRelay(PIN_RELAY2, false);  pinMode(PIN_RELAY2, OUTPUT);
  digitalWrite(PIN_FAN, LOW);   pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_LIGHT, LOW); pinMode(PIN_LIGHT, OUTPUT);

  Serial.begin(115200);
  dfSerial.begin(9600);

  pinMode(PIN_BUSY, INPUT_PULLUP);
  pinMode(PIN_BTN_T1, INPUT_PULLUP);
  pinMode(PIN_BTN_T2, INPUT_PULLUP);
  pinMode(PIN_BTN_CONT, INPUT_PULLUP);
  pinMode(PIN_BTN_STOP, INPUT_PULLUP);
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT);
  setLed(OFF);

  Wire.begin();
#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(25000, true);   // LCD가 빠져도 I2C에서 멈추지 않게
#endif
  lcd.init();                         // 라이브러리 판본에 따라 lcd.begin()
  lcd.backlight();
  lcdLine(0, "NEBULIZER");
  lcdLine(1, "STARTING...");

  Serial.println(F("\n=== 네뷸라이저 컨트롤러 ==="));

  Serial.println(F("DFPlayer 초기화 중..."));
  if (df.begin(dfSerial, true, true)) {
    Serial.println(F("[OK] DFPlayer 연결됨"));
    df.setTimeOut(500);
    df.outputDevice(DFPLAYER_DEVICE_SD);
    df.EQ(DFPLAYER_EQ_NORMAL);
    df.volume(volume);
    dfReady = true;
  } else {
    // 멈추지 않고 안내 음성 없이 진행. 대기 중에 updateDf()가 주기적으로 재연결 시도
    Serial.println(F("[ERR] DFPlayer 연결 실패 - 음성 없이 진행, 주기적으로 재연결 시도 (배선/SD카드 확인)"));
    lcdLine(0, "DFPLAYER ERROR");
    lcdLine(1, "CHECK SD CARD");
    delay(1500);
  }
  dfRetryMs = millis();

  updateTemp(true);
  Serial.print(F("현재 온도: ")); printTemp(); Serial.println();

  Serial.println(F("명령: a=타이머1, b=타이머2, c=연속, d=종료, i=상태"));
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length()) handleCommand(cmd);
  }

  updateTemp(false);
  reportNtc();

  if (pressed(btnStop)) runStop(F("버튼"));
  if (pressed(btnT1))   runStart(MODE_T1,   F("버튼"));
  if (pressed(btnT2))   runStart(MODE_T2,   F("버튼"));
  if (pressed(btnCont)) runStart(MODE_CONT, F("버튼"));

  if (df.available()) {
    uint8_t type = df.readType();
    int value = df.read();
    printDetail(type, value);
    switch (type) {
      case DFPlayerCardOnline:        // 리셋(재연결 시도) 또는 모듈 재시작 뒤에 오는 응답
      case DFPlayerUSBOnline:
      case DFPlayerCardUSBOnline:
      case DFPlayerCardInserted:
        dfOnline();
        break;
      case DFPlayerCardRemoved:
        dfLost(F("SD 제거"));
        break;
      default: break;
    }
    if (!annDone) {
      // 재생 완료 이벤트는 중복으로 오기도 해서, 새 안내 시작 직후의 것은 무시
      if (type == DFPlayerPlayFinished && millis() - annStartMs > 500) annDone = true;
      if (type == DFPlayerError) annDone = true;
    }
  }

  updateAnnounce();
  updateDf();
  updateRun();
  updateOutputs();
  updateLed();
  updateLcd();
}

// ---------------- 버튼 (눌림 순간 1회 true) ----------------
bool pressed(Button& b) {
  bool r = digitalRead(b.pin);
  if (r != b.lastRead) { b.lastRead = r; b.changedAt = millis(); }
  if (millis() - b.changedAt > DEBOUNCE_MS && r != b.stable) {
    b.stable = r;
    return (b.stable == LOW);
  }
  return false;
}

// ---------------- 온도 (NTC) ----------------
void updateTemp(bool force) {
  static unsigned long lastMs = 0;
  static uint8_t badCount = 0;
  unsigned long now = millis();
  if (!force && now - lastMs < 100) return;
  lastMs = now;

  uint16_t sum = 0;
  for (uint8_t i = 0; i < 8; i++) sum += analogRead(PIN_NTC);
  uint16_t adc = sum / 8;
  ntcAdc = adc;

  if (adc <= NTC_ADC_MIN || adc >= NTC_ADC_MAX) {
    // 측정 범위 밖(단선 또는 온도 초과): 0.5초 연속이면 무효 처리
    if (force || ++badCount >= 5) {
      badCount  = 5;
      tempValid = false;
#if NTC_ON_HIGH_SIDE
      tempHot = (adc >= NTC_ADC_MAX);   // 저항이 너무 작음 = 온도 초과
#else
      tempHot = (adc <= NTC_ADC_MIN);
#endif
    }
    return;
  }
  badCount = 0;

#if NTC_ON_HIGH_SIDE
  float r = NTC_R_SERIES * (1023.0f - adc) / adc;
#else
  float r = NTC_R_SERIES * adc / (1023.0f - adc);
#endif
  float t = 1.0f / (1.0f / 298.15f + log(r / NTC_R25) / NTC_BETA) - 273.15f;

  if (!tempValid) { tempC = t; tempValid = true; }
  else            tempC += 0.25f * (t - tempC);
}

// NTC 값 주기 출력 (대기/동작 상태와 무관하게 항상)
void reportNtc() {
  static unsigned long lastMs = 0;
  unsigned long now = millis();
  if (now - lastMs < NTC_REPORT_MS) return;
  lastMs = now;

  Serial.print(F("[NTC] "));
  printTemp();
  Serial.print(F(" (ADC ")); Serial.print(ntcAdc); Serial.println(F(")"));
}

// ---------------- 시퀀스 ----------------
bool isRunning() {
  return state == PREHEAT || state == MIST_ANN || state == MIST;
}

// 목표 온도 도달 여부. 뜨거운 쪽으로 측정 범위를 넘은 경우도 "도달"로 본다
bool tempReached() {
  return tempValid ? (tempC >= TEMP_TARGET_C) : tempHot;
}

// 단선: 차가운 쪽으로 측정 범위를 벗어남
bool sensorOpen() {
  return !tempValid && !tempHot;
}

unsigned long mistMs() {
  return (unsigned long)(runMode == MODE_T2 ? TIMER2_SEC : TIMER1_SEC) * 1000UL;
}

void runStart(RunMode mode, const __FlashStringHelper* src) {
  if (state != IDLE) {
    Serial.println(F("[RUN] 동작/오류 중 - 종료 버튼만 유효"));
    return;
  }
  if (sensorOpen()) {
    // 단선이면 시작하지 않고 대기 유지
    Serial.println(F("[RUN] 시작 불가 - NTC 센서 단선/배선 확인"));
    return;
  }

  runMode      = mode;
  preheated    = false;
  stateStartMs = millis();
  lastReportMs = stateStartMs;
  Serial.print(F("[RUN] 시작 (")); Serial.print(src); Serial.print(F(") "));
  printMode(mode);

  if (!tempReached()) {
    state = PREHEAT;
    Serial.print(F("[RUN] 예열 시작, 현재 ")); printTemp(); Serial.println();
    updateOutputs();
    announce(TRACK_PREHEAT);
  } else {
    // 이미 목표 온도 이상이거나 측정 범위 초과(온도 초과로 간주) → 바로 분무
    Serial.print(F("[RUN] 예열 생략, 현재 ")); printTemp(); Serial.println();
    startMistAnnounce();
  }
}

void startMistAnnounce() {
  state        = MIST_ANN;
  stateStartMs = millis();
  updateOutputs();
  announce(TRACK_MIST_START);
}

void startMist() {
  state        = MIST;
  stateStartMs = millis();
  lastReportMs = stateStartMs;
  Serial.print(F("[RUN] 분무 시작 "));
  if (runMode == MODE_CONT) Serial.println(F("(연속)"));
  else { Serial.print(mistMs() / 1000); Serial.println(F("초")); }
}

void runStop(const __FlashStringHelper* reason) {
  if (state == IDLE) return;
  bool wasFault = (state == FAULT);
  state   = IDLE;
  fault   = FAULT_NONE;
  annDone = true;
  updateOutputs();                    // 음성 재생 전에 출력부터 OFF
  if (wasFault) { Serial.println(F("[ERR] 오류 해제")); return; }
  Serial.print(F("[RUN] 종료 (")); Serial.print(reason); Serial.println(F(")"));
  playTrack(TRACK_MIST_STOP);
}

void enterFault(FaultCode f) {
  bool wasRunning = isRunning();
  state   = FAULT;
  fault   = f;
  annDone = true;
  updateOutputs();
  Serial.print(F("[ERR] ")); printFault(f);
  Serial.println(F(" - 모든 출력 OFF, 종료 버튼으로 해제"));
  if (wasRunning) playTrack(TRACK_MIST_STOP);
}

void updateRun() {
  if (!isRunning()) return;
  unsigned long now = millis();

  // 온도값은 예열 완료(목표 온도 도달) 판단에만 사용.
  // 도달한 뒤(분무 안내, 타이머 진행 중)에는 온도/센서 상태를 참조하지 않음
  switch (state) {
    case PREHEAT:
      if (!preheated) {
        if (sensorOpen()) { enterFault(FAULT_SENSOR); return; }
        if (tempReached()) {
          preheated = true;
          Serial.print(F("[RUN] 예열 완료 ")); printTemp(); Serial.println();
        } else if (now - stateStartMs >= PREHEAT_TIMEOUT_SEC * 1000UL) {
          enterFault(FAULT_PREHEAT);
          return;
        }
      }
      if (preheated && annDone) { startMistAnnounce(); return; }
      break;

    case MIST_ANN:
      if (annDone) { startMist(); return; }
      break;

    case MIST:
      if (runMode != MODE_CONT && now - stateStartMs >= mistMs()) {
        runStop(F("시간 완료"));
        return;
      }
      break;

    default: break;
  }

  if (now - lastReportMs >= 10000UL) {
    lastReportMs += 10000UL;
    printStatus();
  }
}

// ---------------- 안내 음성 ----------------
void announce(int track) {
  annDone     = !dfReady;             // DFPlayer가 없으면 기다리지 않고 바로 다음 단계로
  annBusySeen = false;
  annStartMs  = millis();
  playTrack(track);
}

void updateAnnounce() {
  if (annDone) return;
  unsigned long elapsed = millis() - annStartMs;

  // 보조 감지: BUSY LOW(재생) → HIGH(정지)
  bool busy = (digitalRead(PIN_BUSY) == LOW);
  if (busy) annBusySeen = true;
  else if (annBusySeen && elapsed > 300) { annDone = true; return; }

  if (elapsed >= ANNOUNCE_TIMEOUT) {
    annDone = true;
    // 재생 완료 이벤트도 BUSY 신호도 없었음 → DFPlayer가 응답하지 않는 것으로 봄
    if (!annBusySeen) dfLost(F("안내 재생 응답 없음"));
  }
}

// ---------------- DFPlayer 연결 관리 ----------------
// 명령 프레임을 직접 전송 (응답 요청 없음, 약 10ms).
// 라이브러리 함수는 이전 명령의 응답을 기다리며 최대 0.5초 멈출 수 있어서,
// 재연결 경로에서는 loop가 멈추지 않도록 이쪽을 사용
void dfSendRaw(uint8_t cmd, uint16_t param) {
  uint8_t f[10] = {0x7E, 0xFF, 0x06, cmd, 0x00,
                   (uint8_t)(param >> 8), (uint8_t)param, 0, 0, 0xEF};
  uint16_t sum = 0;
  for (uint8_t i = 1; i <= 6; i++) sum += f[i];
  sum = 0 - sum;
  f[7] = (uint8_t)(sum >> 8);
  f[8] = (uint8_t)sum;
  dfSerial.write(f, sizeof(f));
}

// 연결 확인됨. 리셋 직후 모듈 기본값이 SD 카드/EQ 표준이라 볼륨만 다시 맞춤
void dfOnline() {
  dfSendRaw(0x06, (uint16_t)volume);
  if (!dfReady) Serial.println(F("[OK] DFPlayer 연결됨"));
  dfReady = true;
}

void dfLost(const __FlashStringHelper* why) {
  if (!dfReady) return;
  dfReady   = false;
  annDone   = true;                   // 재생 중이던 안내를 기다리지 않음
  dfRetryMs = millis();
  Serial.print(F("[ERR] DFPlayer 끊김 (")); Serial.print(why);
  Serial.println(F(") - 음성 없이 진행, 대기 중에 재연결 시도"));
}

// DFPlayer가 준비되지 않았으면 대기 중에 주기적으로 리셋 명령을 보냄.
// 모듈이 살아 있으면 1~3초 뒤 "카드 온라인" 응답이 오고, loop()가 그걸 받아 dfOnline() 호출.
// 응답을 여기서 기다리지 않으므로 버튼이 멈추지 않음. 동작 중에는 시도하지 않음
void updateDf() {
  if (dfReady || state != IDLE) return;
  unsigned long now = millis();
  if (now - dfRetryMs < DF_RETRY_MS) return;
  dfRetryMs = now;
  Serial.println(F("[DF] 재연결 시도"));
  dfSendRaw(0x0C, 0);
}

// ---------------- 출력 ----------------
// 모든 출력은 여기서 상태(state)로부터 결정 → 동작 중이 아니면 반드시 OFF
void updateOutputs() {
  bool running = isRunning();

  setRelay(PIN_RELAY1, running);      // 릴레이 1, 2: 시퀀스 시작(예열) ~ 종료
  setRelay(PIN_RELAY2, running);
  digitalWrite(PIN_FAN,   running ? HIGH : LOW);
  digitalWrite(PIN_LIGHT, (state == MIST_ANN || state == MIST) ? HIGH : LOW);
}

void setRelay(uint8_t pin, bool on) {
#if RELAY_ACTIVE_LOW
  digitalWrite(pin, on ? LOW : HIGH);
#else
  digitalWrite(pin, on ? HIGH : LOW);
#endif
}

// ---------------- LED ----------------
void setLed(LedColor c) {
  bool r = (c == RED   || c == WHITE);
  bool g = (c == GREEN || c == WHITE);
  bool b = (c == BLUE  || c == WHITE);
#if LED_COMMON_ANODE
  r = !r; g = !g; b = !b;
#endif
  digitalWrite(PIN_LED_R, r);
  digitalWrite(PIN_LED_G, g);
  digitalWrite(PIN_LED_B, b);
}

void updateLed() {
  LedColor c;
  switch (state) {
    case IDLE:     c = WHITE; break;
    case PREHEAT:  c = RED;   break;
    case MIST_ANN:
    case MIST:     c = GREEN; break;
    default:       c = ((millis() % 400) < 200) ? RED : OFF; break;   // 오류: 빨강 깜빡임
  }

  static int8_t last = -1;
  if ((int8_t)c != last) { setLed(c); last = (int8_t)c; }
}

// ---------------- LCD ----------------
// 바뀐 글자만 다시 써서 I2C 전송 시간을 줄임
void lcdLine(uint8_t row, const char* text) {
  static char shown[2][16];
  bool ended = false, cursorOk = false;
  for (uint8_t i = 0; i < 16; i++) {
    char ch = ' ';
    if (!ended) { if (text[i]) ch = text[i]; else ended = true; }
    if (shown[row][i] == ch) { cursorOk = false; continue; }
    if (!cursorOk) { lcd.setCursor(i, row); cursorOk = true; }
    lcd.write(ch);
    shown[row][i] = ch;
  }
}

void updateLcd() {
  static unsigned long lastMs = 0;
  unsigned long now = millis();
  if (now - lastMs < 200) return;
  lastMs = now;

  char l1[17], l2[17];
  // 온도는 숫자 대신 목표 온도 기준 4글자로만 표시 (HOT = 목표 이상 또는 범위 초과)
  const char* ts = tempReached() ? " HOT" : (sensorOpen() ? " ---" : "COLD");

  switch (state) {
    case IDLE:
      if (sensorOpen())  strcpy_P(l1, PSTR("NTC ERROR"));
      else if (!dfReady) snprintf_P(l1, sizeof(l1), PSTR("READY DFERR %s"), ts);   // 음성 없음
      else               snprintf_P(l1, sizeof(l1), PSTR("READY       %s"), ts);
      snprintf_P(l2, sizeof(l2), PSTR("T1%2u:%02u T2%2u:%02u"),
                 (unsigned)(TIMER1_SEC / 60), (unsigned)(TIMER1_SEC % 60),
                 (unsigned)(TIMER2_SEC / 60), (unsigned)(TIMER2_SEC % 60));
      break;

    case PREHEAT: {
      snprintf_P(l1, sizeof(l1), PSTR("%-6s   PREHEAT"), modeName(runMode));
      // "HEATING." → ".." → "..." 를 0.6초마다 순환
      uint8_t dots = (uint8_t)(((now - stateStartMs) / 600) % 3) + 1;
      strcpy_P(l2, PSTR("HEATING"));
      for (uint8_t i = 0; i < dots; i++) l2[7 + i] = '.';
      l2[7 + dots] = '\0';
      break;
    }

    case MIST_ANN:
    case MIST: {
      snprintf_P(l1, sizeof(l1), PSTR("%-6s      MIST"), modeName(runMode));
      unsigned long elapsed = (state == MIST) ? (now - stateStartMs) : 0;
      if (runMode == MODE_CONT) {
        unsigned long s = elapsed / 1000;                 // 연속: 경과 시간
        unsigned long m = min(s / 60, 999UL);
        snprintf_P(l2, sizeof(l2), PSTR("RUN %3u:%02u %s"), (unsigned)m, (unsigned)(s % 60), ts);
      } else {
        unsigned long dur = mistMs();                     // 타이머: 남은 시간
        unsigned long s = (elapsed >= dur) ? 0 : (dur - elapsed + 999) / 1000;
        snprintf_P(l2, sizeof(l2), PSTR("LEFT %02u:%02u %s"), (unsigned)(s / 60), (unsigned)(s % 60), ts);
      }
      break;
    }

    default:   // FAULT
      strcpy_P(l1, PSTR("ERROR (STOP=CLR)"));
      switch (fault) {
        case FAULT_SENSOR:   strcpy_P(l2, PSTR("NTC SENSOR"));      break;
        case FAULT_PREHEAT:  strcpy_P(l2, PSTR("PREHEAT TIMEOUT")); break;
        default:             l2[0] = '\0';                          break;
      }
      break;
  }

  lcdLine(0, l1);
  lcdLine(1, l2);
}

// ---------------- 공통 ----------------
const char* modeName(RunMode m) {
  switch (m) {
    case MODE_T1: return "TIMER1";
    case MODE_T2: return "TIMER2";
    default:      return "CONT";
  }
}

void printMode(RunMode m) {
  switch (m) {
    case MODE_T1: Serial.print(F("타이머1 ")); Serial.print(TIMER1_SEC); Serial.println(F("초")); break;
    case MODE_T2: Serial.print(F("타이머2 ")); Serial.print(TIMER2_SEC); Serial.println(F("초")); break;
    default:      Serial.println(F("연속")); break;
  }
}

void printFault(FaultCode f) {
  switch (f) {
    case FAULT_SENSOR:   Serial.print(F("NTC 센서 단선"));      break;
    case FAULT_PREHEAT:  Serial.print(F("예열 시간 초과"));     break;
    default:             Serial.print(F("없음"));               break;
  }
}

void printTemp() {
  if (tempValid)    { Serial.print(tempC, 1); Serial.print(F("도")); }
  else if (tempHot) Serial.print(F("측정 범위 초과(뜨거움)"));
  else              Serial.print(F("센서 이상(단선)"));
}

void playTrack(int n) {
  if (!dfReady) { Serial.println(F("  (DFPlayer 미연결 - 음성 생략)")); return; }
  if (n < 1) n = 1;
  if (n > 3000) n = 3000;
  df.playMp3Folder(n);
  Serial.print(F("  ▶ /mp3/"));
  if (n < 1000) Serial.print('0');
  if (n < 100)  Serial.print('0');
  if (n < 10)   Serial.print('0');
  Serial.print(n);
  Serial.println(F(".mp3"));
}

void handleCommand(String cmd) {
  char c = cmd.charAt(0);
  if (isDigit(c)) { playTrack(cmd.toInt()); return; }

  switch (c) {
    // 버튼 4개와 동일하게 동작
    case 'A': case 'a': runStart(MODE_T1,   F("시리얼")); break;
    case 'B': case 'b': runStart(MODE_T2,   F("시리얼")); break;
    case 'C': case 'c': runStart(MODE_CONT, F("시리얼")); break;
    case 'D': case 'd': runStop(F("시리얼")); break;
    case 'i': case 'I': printStatus(); break;
    // DFPlayer 미연결이면 값만 바꿔 두고, 재연결될 때 dfOnline()이 전송
    case '+':
      volume = min(30, volume + 1); if (dfReady) df.volume(volume);
      Serial.print(F("볼륨: ")); Serial.println(volume); break;
    case '-':
      volume = max(0, volume - 1); if (dfReady) df.volume(volume);
      Serial.print(F("볼륨: ")); Serial.println(volume); break;
    case 'v': case 'V':
      volume = constrain(cmd.substring(1).toInt(), 0, 30); if (dfReady) df.volume(volume);
      Serial.print(F("볼륨: ")); Serial.println(volume); break;
    default:
      Serial.println(F("알 수 없는 명령 (a, b, c, d, i)"));
  }
}

void printStatus() {
  Serial.print(F("[상태] "));
  switch (state) {
    case IDLE:     Serial.print(F("대기")); break;
    case PREHEAT:  Serial.print(F("예열 중")); break;
    case MIST_ANN: Serial.print(F("분무 안내 재생 중")); break;
    case MIST: {
      unsigned long elapsed = millis() - stateStartMs;
      if (runMode == MODE_CONT) {
        Serial.print(F("연속 분무 중, 경과 ")); Serial.print(elapsed / 1000);
      } else {
        unsigned long dur = mistMs();
        Serial.print(F("분무 중, 남은 시간 "));
        Serial.print(elapsed >= dur ? 0 : (dur - elapsed + 999) / 1000);
      }
      Serial.print(F("초"));
      break;
    }
    default:       Serial.print(F("오류: ")); printFault(fault); break;
  }
  Serial.print(F(" | 온도 "));
  printTemp();
  Serial.print(F(" | 릴레이 ")); Serial.print(isRunning() ? F("ON") : F("OFF"));
  Serial.print(F(" | 볼륨 ")); Serial.print(volume);
  Serial.println(dfReady ? F(" | 음성 OK") : F(" | 음성 없음(DFPlayer 미연결)"));
}

void printDetail(uint8_t type, int value) {
  switch (type) {
    case TimeOut:              Serial.println(F("[DF] 응답 타임아웃")); break;
    case DFPlayerCardInserted: Serial.println(F("[DF] SD 삽입됨")); break;
    case DFPlayerCardRemoved:  Serial.println(F("[DF] SD 제거됨")); break;
    case DFPlayerPlayFinished:
      Serial.print(F("[DF] 재생 완료: ")); Serial.println(value); break;
    case DFPlayerError:
      Serial.print(F("[DF] 에러: "));
      switch (value) {
        case Busy:         Serial.println(F("SD 인식 중/없음")); break;
        case FileMismatch: Serial.println(F("파일 없음 (/mp3/000n.mp3 확인)")); break;
        case FileIndexOut: Serial.println(F("파일 번호 범위 초과")); break;
        default:           Serial.println(value); break;
      }
      break;
    default: break;
  }
}
