# veda_tcp_raspberrypi

TCP 기반 원격 장치 제어 시스템 (Raspberry Pi 4 서버 / Ubuntu 클라이언트).

LED, 부저, 조도센서, 7세그먼트를 공유 라이브러리(dlopen 플러그인)로 분리하여
멀티스레드 데몬 서버에서 제어한다.

## 빌드

```bash
make
```

## 실행

```bash
# 서버 (데몬)
./exec/server -d

# 클라이언트
./exec/client <서버IP> 9090
```

## 추가 기능

서버 실행 중 `http://<서버IP>:8080` 에서 장치 상태를 실시간으로 확인할 수 있다.
