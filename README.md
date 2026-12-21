# nebulizer-controller

Arduino Nano 로 만든 **네뷸라이저(분무기) 컨트롤러 펌웨어**.
버튼 하나로 예열 → 분무 → 종료 시퀀스를 진행하고, 진행 상황을 음성 안내(DFPlayer Mini),
RGB 상태등, 1602 LCD 로 알려 준다.

![완성한 시제품](./docs/output.png)

*완성한 시제품. LCD 에 대기 화면(`READY COLD` / `T1 1:00 T2 2:00`)이 떠 있다.*

동작하는 모습은 [1분 소개 영상](https://youtu.be/GKNxkSTJDFs)으로 볼 수 있다.

제작 과정은 [영상](https://youtu.be/V19aDINviL8)(약 1시간 5분)으로 남겼다. 완성품이 동작하는 장면은
[1시간 0분 25초 무렵부터](https://youtu.be/V19aDINviL8?t=3625) 나온다.

만들면서 겪은 일은 [`docs/devlog.md`](./docs/devlog.md) 에 날짜순으로 적었고, 온도 환산과 예열 판정
규칙은 [`docs/temperature-sensing.md`](./docs/temperature-sensing.md) 에 있다.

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

온도는 예열 완료 판정에만 쓴다. 130℃ 에 도달한 뒤(분무 안내, 타이머 진행 중)에는 온도값도 센서 상태도
보지 않는다.

### 동작 장면

완성품에서 타이머1 을 눌러 한 번 돌렸을 때의 모습이다.

| 대기 | 예열 | 분무 |
|:---:|:---:|:---:|
| ![대기 중인 전면 패널](./docs/showcase/01-ready.jpg) | ![예열 중인 전면 패널](./docs/showcase/02-preheat.jpg) | ![분무 중인 전면 패널](./docs/showcase/03-mist-lcd.jpg) |
| 흰색 상태등, `READY COLD` | 빨간 상태등, `TIMER1 PREHEAT` | 초록 상태등, 남은 시간 `LEFT 00:22` |
| ![분무 중인 고글 거치부](./docs/showcase/04-mist-chamber.jpg) | ![거치부 위로 피어오르는 안개](./docs/showcase/05-mist-fog.jpg) | ![종료 3초 전의 전체 모습](./docs/showcase/06-mist-wide.jpg) |
| 분무 중인 고글 거치부 | 거치부 위로 피어오르는 안개 | 종료 3초 전 (`LEFT 00:03`) |

## 눈여겨볼 설계

- **출력은 한 곳에서 상태로부터만 계산한다.** `updateOutputs()` 가 매 루프 `state` 를 보고 릴레이 · 팬 ·
  조명을 다시 쓴다. 어떤 경로로 빠져나가든 동작 중이 아니면 출력이 꺼진다.
- **안내 음성의 끝을 세 겹으로 잡는다.** DFPlayer 의 재생 완료 이벤트, BUSY 핀, 8초 타임아웃.
  완료 이벤트가 중복으로 오는 경우를 대비해 새 안내 시작 후 0.5초 안의 이벤트는 버린다.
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
2. [`docs/temperature-sensing.md`](./docs/temperature-sensing.md) — NTC 환산, 측정 범위, 판정 규칙과 그 한계
3. [`docs/hardware.md`](./docs/hardware.md) — BOM, 핀 배치, 배선 주의사항

## 저장소 구조

```
main.cpp          펌웨어 전체 (단일 파일)
mp3/              SD 카드에 그대로 복사하는 안내 음성 3종
docs/             개발 로그와 설계 문서
docs/wiring.svg   핀 결선도 (같은 그림의 PNG: wiring.png)
docs/card.html    결선 카드와 동작 시뮬레이터 (브라우저로 연다)
docs/output.png   완성한 시제품 사진
docs/showcase/    완성품 동작 장면 사진 (sequence.jpg 는 여섯 장을 한 장으로 모은 것)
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
- **센서 회로가 동작 온도를 재지 못한다.** 9.1kΩ 분압으로는 약 202℃ 까지만 읽히는데 장치는 동작 중에
  그보다 뜨거워진다. 펌웨어는 뜨거운 쪽으로 범위를 벗어난 값을 "130℃ 이상" 으로 처리해 넘어간다.
  회로의 한계를 고친 것이 아니며, 고치려면 고정 저항을 낮춰야 한다.
  자세한 내용은 [`docs/temperature-sensing.md`](./docs/temperature-sensing.md).
- **펌웨어에는 과열 차단이 없다.** 넣었다가 뺐다. 위와 같은 이유로 펌웨어는 과열과 센서 단락을
  가려내지 못한다. 가열부에는 온도 퓨즈 같은 **하드웨어 보호가 따로 있어야 한다.**
- **회로도 · 기구물은 포함되어 있지 않다.** 핀 배치 표만 있다. 릴레이에 무엇을 물리는지도 이 저장소
  범위 밖이다.
- **인증받은 제품이 아니다.** 개인 제작 장치의 제어 펌웨어다.
