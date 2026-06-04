/*
 * light.c - 조도센서 + LED 디바이스 플러그인
 *
 * 서버(server.c)가 로드하는 "플러그인" 형태의 모듈이다.
 * 하단의 device_plugin_t 구조체에 init/handle/cleanup 함수를 등록해두면
 * 서버가 시작/명령처리/종료 시점에 알아서 호출해준다.
 * 즉 dht_demo.c처럼 main()에서 while(1)로 직접 도는 독립 프로그램이 아니라,
 * 서버에 끼워넣는 부품(plugin)이라는 점이 가장 큰 차이다.
 */
 #include "device_plugin.h"  /* device_plugin_t, control_request_t, protocol_response 정의 */
 #include "pins.h"           /* PIN_LED_BCM, PIN_LIGHT_SENSOR_BCM 등 핀 번호 매크로 */
 
 #include <pthread.h>
 #include <softPwm.h>
 #include <string.h>
 #include <unistd.h>
 #include <wiringPi.h>
 
 #define PWM_RANGE 100
 
 /*
  * led.c에서 export하는 "사용자가 선택한 밝기" 값.
  * 클라이언트 메뉴 3번(MAX/MID/MIN)이 이 값을 갱신하고,
  * 조도센서 자동모드는 어두울 때 이 밝기로 LED를 켠다.
  */
 extern int led_selected_duty;
 
 /*
  * 센서를 200ms마다 읽는 백그라운드 스레드 관련 상태값들.
  * 여러 스레드(메인 + 센서 스레드)가 동시에 건드리므로 mutex로 보호한다.
  */
 static pthread_t sensor_thread;                                   /* 센서 폴링 스레드 핸들 */
 static pthread_mutex_t sensor_lock = PTHREAD_MUTEX_INITIALIZER;   /* 아래 두 플래그 보호용 잠금 */
 static int sensor_running;      /* 1이면 스레드 계속 돈다. 0이 되면 스레드 종료 */
 static int sensor_monitoring;   /* 1이면 센서값에 따라 LED 자동 제어(자동모드 ON/OFF) */
 
 /*
  * 논리적인 LED 밝기(0~100%)를 실제 softPWM 값으로 변환한다.
  * 이 회로는 active-low라서 LED를 100% 켜려면 PWM 출력은 0이 되어야 한다.
  * 그래서 LED 플러그인(led.c)과 동일하게 active-low일 때 duty를 뒤집는다.
  */
 static int physical_pwm_value(int logical_duty)
 {
 #if LED_ACTIVE_LOW
     return PWM_RANGE - logical_duty;
 #else
     return logical_duty;
 #endif
 }
 
 /*
  * 조도센서 플러그인도 LED 핀을 직접 digitalWrite하지 않고 softPWM으로만 제어한다.
  * softPWM 생성은 libled.so가 먼저 로드되면서 led_init()에서 수행한다.
  */
 static void set_led_pwm(int logical_duty)
 {
     if (logical_duty < 0) {
         logical_duty = 0;
     }
     if (logical_duty > PWM_RANGE) {
         logical_duty = PWM_RANGE;
     }
 
     softPwmWrite(PIN_LED_BCM, physical_pwm_value(logical_duty));
 }
 
 /*
  * 센서값(value)을 보고 LED를 자동으로 켜고 끈다.
  * LIGHT_DETECTED_VALUE는 "빛이 감지됐을 때의 센서 출력값"(pins.h 정의).
  * 빛이 감지되면 -> 밝으니까 LED 끄고(0), 어두우면 -> 메뉴 3번 밝기로 켠다. (가로등 로직)
  */
 static void set_auto_led_by_sensor(int value)
 {
     if (value == LIGHT_DETECTED_VALUE) {
         set_led_pwm(0);     /* 밝음 -> LED OFF */
     } else {
         set_led_pwm(led_selected_duty);   /* 어두움 -> 선택된 PWM 밝기로 LED ON */
     }
 }
 
 /*
  * 백그라운드 센서 스레드의 본체.
  * 200ms마다 깨어나서, 자동모드(monitoring)가 켜져 있으면 센서를 읽고 LED를 갱신한다.
  * dht_demo.c는 main에서 while(1)로 직접 돌았지만, 여기서는 서버가 다른 일(클라이언트
  * 명령 처리 등)을 계속 할 수 있도록 이 감시 루프를 별도 스레드로 분리해 둔 것이 핵심이다.
  */
 static void *sensor_worker(void *arg)
 {
     (void)arg;   /* 사용 안 하는 인자. 컴파일러 경고 방지용 */
 
     while (1) {
         int running;
         int monitoring;
 
         /* 공유 플래그는 잠깐 잠그고 지역변수로 복사 -> 잠금 보유 시간 최소화 */
         pthread_mutex_lock(&sensor_lock);
         running = sensor_running;
         monitoring = sensor_monitoring;
         pthread_mutex_unlock(&sensor_lock);
 
         if (!running) {
             break;   /* cleanup에서 sensor_running=0 으로 만들면 루프 탈출 -> 스레드 종료 */
         }
 
         if (monitoring) {
             /* 자동모드일 때만 센서 한 번 읽어서 LED 자동 제어 */
             set_auto_led_by_sensor(digitalRead(PIN_LIGHT_SENSOR_BCM));
         }
 
         usleep(200000);   /* 0.2초 대기 (= 초당 5회 폴링) */
     }
 
     return NULL;
 }
 
 /*
  * 플러그인 초기화. 서버가 시작할 때 한 번 호출한다.
  * GPIO 준비 -> 핀 방향 설정 -> LED 끄기 -> 센서 스레드 시작 순서.
  * 성공하면 0, 실패하면 -1 반환.
  */
 static int light_init(void)
 {
     /* BCM 핀 번호 기준으로 wiringPi 초기화 (dht_demo.c의 wiringPiSetupGpio()와 동일) */
     if (wiringPiSetupGpio() < 0) {
         return -1;
     }
 
     pinMode(PIN_LIGHT_SENSOR_BCM, INPUT);    /* 센서 핀: 입력 */
     set_led_pwm(0);                          /* 시작 시 LED는 꺼둔 상태로 */
 
     sensor_running = 1;       /* 스레드가 돌도록 */
     sensor_monitoring = 0;    /* 단, 자동모드는 꺼둔 채 시작 (LIGHT ON 명령 받으면 켜짐) */
 
     /* 센서 폴링 스레드 생성. 실패하면 running 되돌리고 에러 반환 */
     if (pthread_create(&sensor_thread, NULL, sensor_worker, NULL) != 0) {
         sensor_running = 0;
         return -1;
     }
 
     return 0;
 }
 
 int light_get_value(void)
 {
     return digitalRead(PIN_LIGHT_SENSOR_BCM);
 }
 
 int light_is_detected(void)
 {
     return light_get_value() == LIGHT_DETECTED_VALUE;
 }
 
 int light_is_monitoring(void)
 {
     int monitoring;
 
     pthread_mutex_lock(&sensor_lock);
     monitoring = sensor_monitoring;
     pthread_mutex_unlock(&sensor_lock);
     return monitoring;
 }
 
 /*
  * 클라이언트 명령 처리기. 서버가 명령을 받을 때마다 모든 플러그인의 handle을 호출한다.
  * 반환값 규칙:
  *   0 = "이 명령은 내 담당이 아님" (서버가 다음 플러그인에게 넘김)
  *   1 = "내가 처리했음" (response에 응답 문자열을 채워줌)
  * 즉 device가 LIGHT/SENSOR가 아니면 0을 돌려 다른 플러그인이 처리하게 비켜준다.
  */
 static int light_handle(const control_request_t *request, char *response, size_t response_size)
 {
     int value;
 
     /* 내 담당 디바이스가 아니면 0 반환하고 빠진다 */
     if (strcmp(request->device, "LIGHT") != 0 && strcmp(request->device, "SENSOR") != 0) {
         return 0;
     }
 
     /* READ / STATUS: 센서값을 즉시 한 번 읽어서 응답 */
     if (strcmp(request->action, "READ") == 0 || strcmp(request->action, "STATUS") == 0) {
         value = digitalRead(PIN_LIGHT_SENSOR_BCM);
        protocol_response(response, response_size, 1, "value=%d , 현재 %s",
                          value, value == LIGHT_DETECTED_VALUE ? "밝음" : "어두움");
         return 1;
     }
 
     /* ON: 자동모드 켜기 (이후 센서 스레드가 어두우면 LED 켜고 밝으면 끔) */
     if (strcmp(request->action, "ON") == 0) {
         pthread_mutex_lock(&sensor_lock);
         sensor_monitoring = 1;
         pthread_mutex_unlock(&sensor_lock);
         protocol_response(response, response_size, 1, "SENSOR monitor ON");
         return 1;
     }
 
     /* OFF: 자동모드 끄기 (센서 스레드는 계속 돌지만 LED를 건드리지 않음) */
     if (strcmp(request->action, "OFF") == 0) {
         pthread_mutex_lock(&sensor_lock);
         sensor_monitoring = 0;
         pthread_mutex_unlock(&sensor_lock);
         protocol_response(response, response_size, 1, "SENSOR monitor OFF");
         return 1;
     }
 
     /* LIGHT/SENSOR는 맞는데 모르는 동작이면 실패 응답 */
     protocol_response(response, response_size, 0, "unknown SENSOR action");
     return 1;
 }
 
 /*
  * 플러그인 정리. 서버 종료 시 호출한다.
  * 스레드를 멈추라고 신호(running=0)를 준 뒤, 완전히 끝날 때까지 기다렸다가(join) LED를 끈다.
  */
 static void light_cleanup(void)
 {
     pthread_mutex_lock(&sensor_lock);
     sensor_running = 0;       /* 센서 스레드 루프 탈출 신호 */
     sensor_monitoring = 0;
     pthread_mutex_unlock(&sensor_lock);
 
     pthread_join(sensor_thread, NULL);   /* 스레드가 실제로 끝날 때까지 대기 */
     set_led_pwm(0);                      /* 마무리로 LED 끄기 */
 }
 
 /*
  * 이 플러그인의 "명함". 서버는 이 구조체를 통해 init/handle/cleanup 함수를 찾아 호출한다.
  */
 static const device_plugin_t plugin = {
     .name = "LIGHT",
     .init = light_init,
     .handle = light_handle,
     .cleanup = light_cleanup
 };
 
 /*
  * 서버가 플러그인을 등록할 때 호출하는 진입점.
  * 위 plugin 구조체의 주소를 넘겨주면 서버가 그걸 목록에 추가한다.
  */
 const device_plugin_t *device_plugin_entry(void)
 {
     return &plugin;
 }
 