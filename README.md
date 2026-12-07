# nebulizer-controller

Arduino Nano 로 만든 **네뷸라이저(분무기) 컨트롤러 펌웨어**.
버튼 하나로 예열 → 분무 → 종료 시퀀스를 진행하고, 진행 상황을 음성 안내(DFPlayer Mini),
RGB 상태등, 1602 LCD 로 알려 준다.

![완성한 시제품](./docs/output.png)

*완성한 시제품. LCD 에 대기 화면(`READY COLD` / `T1 1:00 T2 2:00`)이 떠 있다.*

제작 과정은 [영상](https://youtu.be/V19aDINviL8)(약 1시간 5분)으로 남겼다. 완성품이 동작하는 장면은
[1시간 0분 25초 무렵부터](https://youtu.be/V19aDINviL8?t=3625) 나온다.

이 저장소의 알맹이는 시퀀스가 아니라 **예열 완료 판정**이다. 처음에는 "180초 기다리기" 였던
예열을 NTC 온도 판정으로 바꿨는데, 이 장치는 동작 중에 센서가 잴 수 있는 범위(약 202℃)를
넘어 버린다. 값을 못 읽는 상태를 "오류"로 볼지 "충분히 뜨겁다"로 볼지 정리한 내용이
[`docs/temperature-sensing.md`](./docs/temperature-sensing.md) 이고, 거기까지 간 과정을
날짜순으로 적은 것이 [`docs/devlog.md`](./docs/devlog.md) 다.

---

## 구성

| 구분 | 부품 | 핀 | 역할 |
|---|---|---|---|
| 입력 | 택트 스위치 ×4 | D2 · D3 · D5 · D6 | 타이머1 · 타이머2 · 연속 · 종료 |
| 입력 | NTC 10kΩ (B3950) + 9.1kΩ 분압 | A0 | 예열 완료 판정 |
| 출력 | 릴레이 2채널 | A1 · A2 | 장치 부하 구동. 두 채널은 항상 같이 켜지고 같이 꺼진다 |
| 출력 | 팬 | D12 | 시퀀스 동안 ON |
| 출력 | 조명 | A3 | 분무 동안 ON |
| 표시 | RGB 모듈 | D7(B) · D8(G) · D9(R) | 상태등 |
| 표시 | 1602 LCD (I2C) | A4 · A5 | 선택한 타이머, 남은 시간, 온도 상태 |
| 음성 | DFPlayer Mini | D10 · D11, BUSY D4 | 안내 음성 3종 |

![네뷸라이저 컨트롤러 핀 결선도](./docs/wiring.svg)

BOM 과 배선 주의사항은 [`docs/hardware.md`](./docs/hardware.md).
핀을 눌러 보는 결선 카드와 동작 시뮬레이터는 [`docs/card.html`](./docs/card.html) 에 있다.
내려받아 브라우저로 열면 된다.

## 동작 시퀀스

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> PREHEAT: 시작 버튼, 130도 미만
    IDLE --> MIST_ANN: 시작 버튼, 130도 이상
    PREHEAT --> MIST_ANN: 130도 도달
    MIST_ANN --> MIST: 안내 음성 종료
    MIST --> IDLE: 타이머 완료
    PREHEAT --> FAULT: 단선 또는 10분 초과
    FAULT --> IDLE: 종료 버튼
```

종료 버튼은 어느 단계에서든 즉시 `IDLE` 로 돌아간다 (그림에서는 생략).

1. **시작** — 타이머1(60초) · 타이머2(120초) · 연속 중 하나를 누르면 바로 시퀀스가 시작된다.
2. **예열** — 온도가 130℃ 미만이면 "예열을 시작합니다." 와 함께 팬 · 릴레이를 켜고 130℃ 를 기다린다.
   이미 130℃ 이상이면 예열을 건너뛴다.
3. **분무** — "분무를 시작합니다." 와 함께 조명을 켜고, **안내 음성이 끝난 뒤부터** 타이머를 센다.
   연속 모드는 시간 제한 없이 종료 버튼으로만 끝난다.
4. **종료** — "분무를 종료합니다." 와 함께 릴레이 · 팬 · 조명을 모두 끈다.

| 상태 | RGB | LCD 1행 / 2행 | 릴레이 1·2 | 팬 | 조명 |
|---|---|---|---|---|---|
| `IDLE` 대기 | 흰색 | `READY       COLD` / `T1 1:00 T2 2:00` | OFF | OFF | OFF |
| `PREHEAT` 예열 | 빨강 | `TIMER1   PREHEAT` / `HEATING...` | ON | ON | OFF |
| `MIST_ANN` 분무 안내 | 초록 | `TIMER1      MIST` / `LEFT 01:00  HOT` | ON | ON | ON |
| `MIST` 분무 | 초록 | 남은 시간 카운트다운 (연속은 경과 시간) | ON | ON | ON |
| `FAULT` 오류 | 빨강 깜빡임 | `ERROR (STOP=CLR)` / 원인 | OFF | OFF | OFF |

LCD 에는 온도를 숫자로 보여 주지 않는다. 130℃ 를 기준으로 `HOT` / `COLD` 만 표시하고,
예열 중에는 `HEATING.` → `HEATING..` → `HEATING...` 이 순환한다. 숫자는 시리얼 로그로만 나온다.
DFPlayer 가 연결되지 않은 동안에는 대기 화면이 `READY DFERR COLD` 로 바뀐다.

## 눈여겨볼 설계

- **온도는 예열 완료 판정에만 쓴다.** 130℃ 에 도달한 뒤(분무 안내, 타이머 진행 중)에는 온도값도
  센서 상태도 보지 않는다. 동작 중에 센서 범위를 넘는 것이 이 장치의 정상 상태이기 때문이다.
- **측정 범위 초과 = `HOT`.** 뜨거운 쪽으로 범위를 벗어난 값은 오류가 아니라 "130℃ 이상" 과 똑같이
  취급한다. 차가운 쪽으로 벗어난 값(단선)만 오류다. 근거는 [`docs/temperature-sensing.md`](./docs/temperature-sensing.md).
- **출력은 한 곳에서 상태로부터만 계산한다.** `updateOutputs()` 가 매 루프 `state` 를 보고 릴레이 · 팬 ·
  조명을 다시 쓴다. 어떤 경로로 빠져나가든 동작 중이 아니면 출력이 꺼진다.
- **안내 음성의 끝을 세 겹으로 잡는다.** DFPlayer 의 재생 완료 이벤트, BUSY 핀, 8초 타임아웃.
  완료 이벤트가 중복으로 오는 경우를 대비해 새 안내 시작 후 0.5초 안의 이벤트는 버린다.
- **DFPlayer 가 없어도 멈추지 않는다.** 초기화에 실패하면 안내 음성만 건너뛰고 시퀀스는 그대로 돈다.
  대기 중 10초마다 리셋 명령을 보내 다시 연결을 시도하는데, 응답을 기다리지 않고 보내기만 해서
  그동안에도 버튼이 멈추지 않는다.
- **부팅 시 릴레이가 튀지 않게 한다.** OFF 레벨을 먼저 쓰고 나서 `OUTPUT` 으로 바꾸고,
  부트로더가 깜빡이는 D13 은 출력에 쓰지 않는다.
- **LCD 가 제어 루프를 붙잡지 않게 한다.** I2C 에 25ms 타임아웃을 걸어 LCD 가 빠졌을 때 루프가
  I2C 에서 멈추지 않게 했고, LCD 는 바뀐 글자만 다시 써서 전송 시간을 줄인다.

## 시리얼 명령

115200 baud, 줄 끝은 Newline.

| 입력 | 동작 |
|---|---|
| `a` / `b` / `c` / `d` | 타이머1 / 타이머2 / 연속 / 종료 버튼과 동일 |
| `i` | 현재 상태 출력 |
| 숫자 `n` | `/mp3/000n.mp3` 재생 (테스트) |
| `+` / `-` / `v숫자` | 볼륨 조절 (0~30) |

5초마다 `[NTC] 25.3도 (ADC 512)` 형식으로 온도와 ADC 원시값이 자동 출력된다.

## 읽는 순서

1. [`docs/devlog.md`](./docs/devlog.md) — 시간 기반 예열에서 지금 구조까지, 날짜순 개발 로그
2. [`docs/temperature-sensing.md`](./docs/temperature-sensing.md) — **NTC 환산, 측정 범위, 판정 규칙.** 이 프로젝트의 핵심
3. [`docs/hardware.md`](./docs/hardware.md) — BOM, 핀 배치, 배선 주의사항

## 저장소 구조

```
main.cpp          펌웨어 전체 (단일 파일)
mp3/              SD 카드에 그대로 복사하는 안내 음성 3종
docs/             개발 로그와 설계 문서
docs/wiring.svg   핀 결선도 (같은 그림의 PNG: wiring.png)
docs/card.html    결선 카드와 동작 시뮬레이터 (브라우저로 연다)
docs/output.png   완성한 시제품 사진
docs/blog-post.md 블로그 게시글 원고 (concept.png, card-sim.png 는 이 글에 쓰는 그림)
```

## 빌드 · 업로드

`main.cpp` 는 Arduino 스케치 규칙(폴더명 = `.ino` 파일명)에 맞춰 복사한 뒤 빌드한다.

```bash
arduino-cli lib install "DFRobotDFPlayerMini" "LiquidCrystal I2C"

mkdir -p build/nebulizer && cp main.cpp build/nebulizer/nebulizer.ino
arduino-cli compile --fqbn arduino:avr:nano build/nebulizer
arduino-cli upload  --fqbn arduino:avr:nano -p COM3 build/nebulizer
```

- 보드: Arduino Nano (ATmega328P). 구형 부트로더면 `--fqbn arduino:avr:nano:cpu=atmega328old`
- 사용량: 플래시 약 63%, RAM 약 39%
- `LiquidCrystal_I2C` 는 판본에 따라 초기화 함수 이름이 다르다. 이 코드는 `lcd.init()` 을 쓰며,
  `lcd.begin()` 만 있는 판본이면 `setup()` 의 그 한 줄만 바꾸면 된다.
- SD 카드는 FAT32 로 포맷하고 `mp3/` 폴더를 그대로 복사한다.

| 파일 | 안내 |
|---|---|
| `mp3/0001.mp3` | "분무를 시작합니다." |
| `mp3/0002.mp3` | "분무를 종료합니다." |
| `mp3/0003.mp3` | "예열을 시작합니다." |

## clone 만으로는 동작하지 않는다

컴파일은 되지만, 그대로 올려서 의도대로 도는 물건은 아니다.

- **하드웨어가 있어야 한다.** BOM 은 [`docs/hardware.md`](./docs/hardware.md).
- **온도 상수는 이 개체의 값이다.** NTC 10kΩ / B3950, 고정 저항 9.1kΩ, NTC 가 5V 쪽에 있는 분압.
  센서나 저항이 다르면 `NTC_R25` · `NTC_BETA` · `NTC_R_SERIES` · `NTC_ON_HIGH_SIDE` 를 다시 맞춰야 한다.
- **130℃ 와 60 · 120초는 이 장치에 맞춘 값이다.** `TEMP_TARGET_C`, `TIMER1_SEC`, `TIMER2_SEC`.
- **펌웨어에는 과열 차단이 없다.** 넣었다가 뺐다. 정상 동작 온도가 센서 범위를 넘는 장치라서
  펌웨어로는 "과열" 을 가려낼 수 없기 때문이다. 가열부에는 온도 퓨즈 같은 **하드웨어 보호가 따로
  있어야 한다.**
- **회로도 · 기구물은 포함되어 있지 않다.** 핀 배치 표만 있다. 릴레이에 무엇을 물리는지도 이 저장소
  범위 밖이다.
- **인증받은 제품이 아니다.** 개인 제작 장치의 제어 펌웨어다.
