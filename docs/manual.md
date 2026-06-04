# 개발 매뉴얼

## 프로젝트 개요

Ubuntu 20.04 클라이언트가 메뉴를 통해 TCP 명령을 전송하고, Raspberry Pi Ubuntu 20.04 서버 데몬이 명령을 수신하여 GPIO 장치를 제어한다. 서버는 wiringPiD 구조를 참고하여 daemonise, network, device manager, device library를 분리했다.

## 구성

- `exec/server`: Raspberry Pi에서 실행하는 장치 제어 데몬
- `exec/client`: Ubuntu에서 실행하는 메뉴 기반 제어 클라이언트
- `exec/lib/*.so`: LED, 부저, 조도센서, 7세그먼트 동적 라이브러리
- `misc/device-server.service`: systemctl 등록용 service 파일

## 세부 구현

- 서버는 `daemonise.c`를 통해 fork, setsid, PID file 생성 방식으로 daemon process가 된다.
- 서버 네트워크 처리는 `network.c`로 분리했다.
- 서버는 클라이언트 접속마다 pthread session thread를 생성한다.
- 서버는 device manager에서 `dlopen`, `dlsym`으로 장치별 `.so` 파일을 로딩한다.
- LED는 `libled.so`에서 wiringPi softPwm으로 MAX/MID/MIN 밝기를 제어한다.
- LED 회로는 풀업 active-low이므로 ON은 GPIO LOW, OFF는 GPIO HIGH로 처리한다.
- 부저는 `libbuzzer.so`에서 melody worker thread로 on/off 제어한다.
- 조도센서는 `liblight.so`에서 monitor thread를 사용하며, 빛 감지 여부에 따라 LED를 자동 제어한다.
- 7세그먼트는 `libsevenseg.so`에서 공통 애노드 + 74LS47 BCD 입력 A/B/C/D를 제어한다.
- 7세그먼트 countdown은 별도 thread에서 처리하고, 0이 되면 부저를 울린다.
- Ubuntu 클라이언트는 SIGINT만 종료로 처리하고 SIGTERM/SIGHUP/SIGQUIT는 무시한다.

## 실행

Raspberry Pi:

```bash
make server
sudo ./exec/server --port 9090 --plugin-dir ./exec/lib
```

Ubuntu:

```bash
make client
./exec/client <raspberry-pi-ip> 9090
```

systemctl:

```bash
sudo cp misc/device-server.service /etc/systemd/system/device-server.service
sudo systemctl daemon-reload
sudo systemctl start device-server
sudo systemctl enable device-server
```
