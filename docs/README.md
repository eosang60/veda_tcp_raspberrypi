# TCP 기반 원격 장치 제어 시스템 — 제출 문서

심화 실습 평가2 (리눅스 프로그래밍) / 작성자: 어형진

라즈베리파이4(서버, 데몬) ↔ 우분투(클라이언트)가 TCP로 통신하여 LED·부저·조도센서·7세그먼트를 원격 제어한다.
각 장치 제어 로직은 공유 라이브러리(.so)로 분리하고 서버가 `dlopen`으로 동적 로딩한다.

## 평가 기준 항목별 구현 여부

### 필수 요구사항
- [v] 멀티프로세스 또는 스레드 이용한 장치 제어 (접속별 세션 스레드 + 부저/센서/카운트다운 워커 스레드, pthread)
- [v] 대상 장치 4종 제어: LED / 부저 / 조도센서 / 7세그먼트
- [v] 장치 제어 프로그램을 공유 라이브러리(.so) 형식으로 작성
- [v] 동적 라이브러리 기능 이용: `dlopen` / `dlsym` / `dlclose` (서버 재빌드 없이 .so만 교체하면 업그레이드)
- [v] 클라이언트 실행 중 강제 종료 방지 시그널 처리 (단, INT 신호에만 종료)
- [v] 서버는 대몬(Daemon) 프로세스 형식으로 구성 (`-d`/`--daemon`, 이중 fork + setsid)
- [v] 빌드 자동화 (make)

### 장치별 기능
- [v] LED ON / OFF
- [v] LED 밝기 3단계(최대/중간/최저) PWM 제어 (wiringPi softPWM)
- [v] LED 풀업(active-low) 회로 반영 (ON=GPIO LOW, OFF=GPIO HIGH)
- [v] 부저 (멜로디) 소리 ON / OFF
- [v] 조도센서 값 확인 (`LIGHT READ`)
- [v] 빛 미감지 시 LED ON / 빛 감지 시 LED OFF (자동 감시 모드)
- [v] 공통 애노드 7세그먼트 + 74LS47 BCD 디코더 (A/B/C/D 입력만 제어)
- [v] 7세그먼트 숫자(0~9) 표시 후 1초 간격 카운트다운, 0 도달 시 부저 울림
- [v] 카운트다운 중단 (`SEG STOP`)

### 추가 기능
- [v] HTTP 상태 모니터링 웹페이지 (`http://<서버IP>:8080`, 0.2초 자동 새로고침)

## 폴더 구조
```text
.
├── code/
│   ├── client/      # 우분투 제어 클라이언트 소스
│   └── server/      # 라즈베리파이 데몬 서버 + 장치 라이브러리 소스
├── docs/
│   ├── manual.pdf   # 개발 보고서(개요/일정/세부구현/문제점)
│   ├── README.md    # 본 문서 (평가 항목별 구현 여부)
│   └── running.txt  # 클라이언트 실행 화면 캡처
├── exec/
│   ├── client       # 클라이언트 실행 파일
│   ├── server       # 서버 실행 파일
│   └── lib/         # 장치별 동적 라이브러리(.so)
├── misc/            # 기타(핀맵, 회로 노트, systemd 서비스 예시)
└── Makefile
```

## 빌드
```bash
make
```
산출물: `exec/server`, `exec/client`, `exec/lib/{libled,libbuzzer,liblight,libsevenseg}.so`

## 실행
```bash
# 서버 (라즈베리파이) — 데몬 실행
./exec/server -d

# 서버 — 포그라운드 실행(로그를 화면에서 확인)
./exec/server

# 클라이언트 (우분투)
./exec/client <서버IP> 9090
```
- 데몬 실행 시 플러그인 경로는 실행 파일 위치(`/proc/self/exe`) 기준으로 자동 계산되어, 어느 위치에서 실행해도 `exec/lib`를 찾는다.
- 서버 실행 중 브라우저로 `http://<서버IP>:8080` 접속 시 장치 상태가 실시간 표시된다.

## 클라이언트 메뉴
```text
1. LED ON
2. LED OFF
3. Set Brightness   (MAX/MID/MIN)
4. BUZZER ON (play melody)
5. BUZZER OFF (stop)
6. SENSOR ON (감시 시작)
7. SENSOR OFF (감시 종료)
8. SEGMENT DISPLAY (숫자 표시 후 카운트다운)
9. SEGMENT STOP (카운트다운 중단)
10. LIGHT READ
0. Exit
```

## 핀 배치 (BCM 기준, `code/server/include/pins.h`)
| 장치 | BCM 핀 | 비고 |
|---|---|---|
| LED | 12 | softPWM, active-low |
| 부저 | 21 | 멜로디 출력 |
| 조도센서 | 11 | 디지털 입력 (LIGHT_DETECTED_VALUE=0) |
| 7세그먼트 A/B/C/D | 14 / 15 / 18 / 23 | 74LS47 BCD 입력, 공통 애노드 |

배선이 다르면 `code/server/include/pins.h`만 수정 후 다시 빌드한다.
