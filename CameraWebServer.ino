#include "esp_camera.h"
#include <WiFi.h>
#include <TelnetStream.h> 
#include <ArduinoOTA.h>   
#define Smoke_sensor   13
#define Flame_sensor   14
#define Buzzer         15
// 
#define CAMERA_MODEL_AI_THINKER
#include "camera_pins.h"

#ifndef LED_GPIO_NUM
  #define LED_GPIO_NUM 4
#endif
#define Red_led LED_GPIO_NUM

const char *ssid     = "hangnganhonha";
const char *password = "29151516";

void startCameraServer();

bool fire_smoke_detect() {
  int flame_status = digitalRead(Flame_sensor);
  int smoke_status = digitalRead(Smoke_sensor);
  return (flame_status == LOW) || (smoke_status == LOW);
}

void trigger_Alarm() {
  static unsigned long prevmillis = 0;
  static bool buzzer_state = false;
  const unsigned long beep_interval = 100;

  digitalWrite(Red_led, HIGH);
  TelnetStream.println("!!! ALARM: FIRE/SMOKE DETECTED !!!"); // Gửi log qua Telnet

  if (millis() - prevmillis >= beep_interval) {
    prevmillis = millis();
    buzzer_state = !buzzer_state;
    digitalWrite(Buzzer, buzzer_state ? HIGH : LOW);
  }
}

void setup() {
  Serial.begin(115200);
  // TelnetStream.begin(); 

  Serial.setDebugOutput(true);
  Serial.println();

  pinMode(Smoke_sensor, INPUT_PULLUP);
  pinMode(Flame_sensor, INPUT_PULLUP);
  pinMode(Red_led, OUTPUT);
  pinMode(Buzzer, OUTPUT);
  digitalWrite(Red_led, LOW);
  digitalWrite(Buzzer, LOW);

  camera_config_t config = {};

  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size = FRAMESIZE_VGA;
  config.jpeg_quality = 12;
  config.fb_count = 1;
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  config.fb_location = CAMERA_FB_IN_DRAM;
  if (psramFound()) {
    config.jpeg_quality = 10;
    config.fb_count = 2;
    config.grab_mode = CAMERA_GRAB_LATEST;
    config.fb_location = CAMERA_FB_IN_PSRAM;
  }
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x\n", err);
    while (true) { delay(1000); }
  }


  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(ssid, password);

  Serial.print("WiFi connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");

  TelnetStream.begin();
  TelnetStream.println("\nWiFi connected");

  // ====== OTA (Over-The-Air) ======
  ArduinoOTA.setHostname("ESP32-Camera");
  ArduinoOTA.onStart([]() {
    Serial.println("OTA Start");
    TelnetStream.println("OTA Start");
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("\nOTA End");
    TelnetStream.println("\nOTA End");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    char buf[64];
    int pct = (progress * 100) / total;
    snprintf(buf, sizeof(buf), "OTA Progress: %u%%", pct);
    Serial.println(buf);
    TelnetStream.println(buf);
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("OTA Error[%u]\n", error);
    TelnetStream.printf("OTA Error[%u]\n", error);
  });
  ArduinoOTA.begin();

  // ====== WEBSERVER ======
  startCameraServer();

  Serial.print("Camera Ready! Use 'http://");
  TelnetStream.print("Camera Ready! Use 'http://");
  Serial.print(WiFi.localIP());
  TelnetStream.print(WiFi.localIP());
  Serial.println("' to connect");
  TelnetStream.println("' to connect");
  
  TelnetStream.println("\nTelnet logging started!");
}

void loop() {
  if (fire_smoke_detect()) {
    trigger_Alarm();
  } else {
    digitalWrite(Red_led, LOW);
    digitalWrite(Buzzer, LOW);
  }

  ArduinoOTA.handle();

  delay(100); // Tăng delay
}