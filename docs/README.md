# 심화 실습 평가2 - TCP 원격 장치 제어

## 제출 폴더 구조

```text
.
├── code/
│   ├── client/      # Ubuntu 제어 클라이언트 소스
│   └── server/      # Raspberry Pi 데몬 서버 소스, 장치 라이브러리 소스
├── docs/
│   ├── manual.pptx
│   ├── README.md
│   └── running.txt
├── exec/
│   ├── client       # Ubuntu에서 실행
│   ├── server       # Raspberry Pi에서 실행
│   └── lib/         # 장치별 동적 라이브러리(.so)
└── misc/
    ├── device-server.service
    ├── circuit_note.txt
    └── pin_map.txt
```

## 실행 역할

- Raspberry Pi Ubuntu 20.04: `exec/server` 실행. 데몬 서버로 동작하며 GPIO 장치를 직접 제어한다.
- Ubuntu 20.04: `exec/client` 실행. 메뉴를 출력하고 TCP로 Raspberry Pi 서버에 명령을 보낸다.
- 장치 기능은 `exec/lib/*.so` 동적 라이브러리로 분리되어 서버가 실행 시 `dlopen()`으로 로딩한다.

## 빌드

Raspberry Pi와 Ubuntu에 같은 폴더를 옮긴 뒤 각 장비에서 빌드한다. CPU 아키텍처가 다르므로 실행 파일은 각 장비에서 따로 빌드하는 것이 안전하다.

```bash
sudo apt update
sudo apt install -y build-essential make wiringpi
make server
```

Ubuntu 제어 PC에는 wiringPi가 필요 없으므로 클라이언트만 빌드한다.

```bash
sudo apt update
sudo apt install -y build-essential make
make client
```

빌드 결과:

```text
exec/server
exec/client
exec/lib/libled.so
exec/lib/libbuzzer.so
exec/lib/liblight.so
exec/lib/libsevenseg.so
```

## 실행

Raspberry Pi 서버 foreground 실행:

```bash
sudo ./exec/server --port 9090 --plugin-dir ./exec/lib
```

Raspberry Pi 서버 daemon 실행:

```bash
sudo ./exec/server --daemon --port 9090 --plugin-dir ./exec/lib
```

systemctl 등록:

```bash
sudo cp misc/device-server.service /etc/systemd/system/device-server.service
sudo systemctl daemon-reload
sudo systemctl start device-server
sudo systemctl status device-server
sudo systemctl enable device-server
```

`misc/device-server.service`의 `/home/ubuntu/my_server` 경로는 실제 프로젝트 위치에 맞게 수정한다.

Ubuntu 클라이언트 실행:

```bash
./exec/client <raspberry-pi-ip> 9090
```

## 구현 기능 체크리스트

- [v] TCP를 이용한 원격 장치 제어
- [v] C 언어로 전체 구현
- [v] Raspberry Pi 서버와 Ubuntu 클라이언트 분리
- [v] 서버는 데몬 프로세스 형식으로 구성: `--daemon`, PID file, systemd service
- [v] 멀티 프로세스 사용: 서버 daemonize 과정에서 fork/setsid/fork 수행
- [v] `misc/device-server.service`로 systemctl 실행 지원
- [v] 멀티스레드 사용: 서버 client session thread, 부저 melody thread, 조도센서 monitor thread, 7세그먼트 countdown thread
- [v] mutex 사용: 서버 장치 명령 dispatch 보호, 각 장치 worker state 보호
- [v] 장치 제어 프로그램을 공유 라이브러리 형식으로 작성
- [v] 동적 라이브러리 사용: `dlopen()`, `dlsym()`, `dlclose()`
- [v] LED 라이브러리 분리: `libled.so`
- [v] 부저 라이브러리 분리: `libbuzzer.so`
- [v] 조도센서 라이브러리 분리: `liblight.so`
- [v] 7세그먼트 라이브러리 분리: `libsevenseg.so`
- [v] LED on/off 제어
- [v] LED 밝기 제어: MAX/MID/MIN, wiringPi softPwm 사용
- [v] LED 풀업 회로 반영: active-low, ON=GPIO LOW, OFF=GPIO HIGH
- [v] 부저 on/off 및 melody 재생
- [v] 조도센서 값 확인: `LIGHT READ`
- [v] 조도센서 감시 시작/종료: `SENSOR ON`, `SENSOR OFF`
- [v] 빛 미감지 시 LED on, 빛 감지 시 LED off
- [v] 공통 애노드 7세그먼트 지원
- [v] 74LS47 BCD driver 사용: Raspberry Pi는 A/B/C/D 입력만 제어
- [v] 7세그먼트 숫자 표시 및 countdown
- [v] countdown 0 도달 시 부저 울림
- [v] countdown 중단: `SEG STOP`
- [v] 클라이언트 실행 중 강제 종료 방지 signal 처리: SIGINT만 종료, SIGTERM/SIGHUP/SIGQUIT 무시
- [v] Makefile 기반 빌드 자동화

## 명령 메뉴

```text
[ Device Control Menu ]
1. LED ON
2. LED OFF
3. Set Brightness
4. BUZZER ON (play melody)
5. BUZZER OFF (stop)
6. SENSOR ON (감시 시작)
7. SENSOR OFF (감시 종료)
8. SEGMENT DISPLAY (숫자 표시 후 카운트다운)
9. SEGMENT STOP (카운트다운 중단)
10. LIGHT READ
0. Exit
```

## 회로 설정

핀 설정은 `code/server/include/pins.h`에서 관리한다.

```c
#define PIN_LED_BCM 12
#define LED_ACTIVE_LOW 1
#define PIN_BUZZER_BCM 18
#define PIN_LIGHT_SENSOR_BCM 24
#define SEGMENT_COMMON_ANODE 1
#define SEGMENT_DRIVER_74LS47 1
#define PIN_SEG_A_BCM 5
#define PIN_SEG_B_BCM 6
#define PIN_SEG_C_BCM 13
#define PIN_SEG_D_BCM 19
```

LED는 풀업 회로이므로 active-low로 제어한다. 7세그먼트는 공통 애노드 타입이며 74LS47을 사용하므로 코드에서는 BCD 입력 A/B/C/D만 출력한다.
