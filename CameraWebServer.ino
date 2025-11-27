#include "esp_camera.h"
#include <WiFi.h>
#include <TelnetStream.h> 
#include <ArduinoOTA.h>
#include <HTTPClient.h>

// ================= CONFIGURATION =================
// 1. Cấu hình Mạng & Server
const char* WIFI_SSID     = "hangnganhonha";
const char* WIFI_PASS     = "29151516";

// LƯU Ý: Thay IP này bằng IP máy tính bạn vừa tìm được (192.168.27.xxx)
const char* SERVER_IP     = "192.168.27.55"; 
const int   SERVER_PORT   = 8000;

// 2. Cấu hình Pin (Chân kết nối)
#define PIN_SMOKE_SENSOR  13
#define PIN_FLAME_SENSOR  14
#define PIN_BUZZER        15
// LED báo trạng thái (Trên ESP32-CAM thường là GPIO 4 cho đèn Flash hoặc 33 cho đèn đỏ nhỏ)
#define PIN_LED_ALARM     4 

// 3. Cấu hình Thời gian
const unsigned long SEND_INTERVAL_MS = 5000; // 5 giây gửi 1 lần

// ================= CAMERA PINS =================
#define CAMERA_MODEL_AI_THINKER
#include "camera_pins.h"

// ================= GLOBALS =================
unsigned long lastSendTime = 0;
String serverApiUrl = ""; // Sẽ được tạo tự động trong setup()

// ================= FUNCTIONS =================

// 1. Hàm khởi tạo Camera (Tách ra cho gọn)
bool initCamera() {
  camera_config_t config;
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
    return false;
  }
  return true;
}

// 2. Hàm kết nối WiFi
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false); // Quan trọng cho sự ổn định
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

// 3. Hàm gửi dữ liệu lên Django
void sendDataToBackend() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wifi Lost! Reconnecting...");
    WiFi.reconnect();
    return;
  }

  HTTPClient http;
  
  // Đọc cảm biến: LOW(0) là Có cháy/khói -> chuyển thành 100.0
  float flameValue = (digitalRead(PIN_FLAME_SENSOR) == LOW) ? 100.0 : 0.0;
  float smokeValue = (digitalRead(PIN_SMOKE_SENSOR) == LOW) ? 100.0 : 0.0;

  // Tạo chuỗi JSON bằng snprintf (Hiệu quả hơn cộng chuỗi)
  char jsonBuffer[128];
  snprintf(jsonBuffer, sizeof(jsonBuffer), 
           "{\"device\": \"ESP32-01\", \"smoke\": %.1f, \"flame\": %.1f, \"unit\": \"%%\"}", 
           smokeValue, flameValue);

  // Gửi Request
  http.begin(serverApiUrl);
  http.addHeader("Content-Type", "application/json");
  
  int httpResponseCode = http.POST(jsonBuffer);

  if (httpResponseCode > 0) {
    // Thành công - Không cần in ra log để đỡ rối trừ khi cần debug
    // Serial.printf("Sent OK. Code: %d\n", httpResponseCode);
  } else {
    Serial.printf("Error sending POST: %s\n", http.errorToString(httpResponseCode).c_str());
    TelnetStream.printf("API Error: %d\n", httpResponseCode);
  }
  
  http.end();
}

// 4. Hàm xử lý Báo động (Non-blocking Blink/Beep)
void handleAlarm() {
  static unsigned long prevAlarmMillis = 0;
  static bool toggleState = false;
  const unsigned long BEEP_INTERVAL = 100; // Tốc độ nháy/kêu

  digitalWrite(PIN_LED_ALARM, HIGH); // Đèn đỏ luôn sáng khi có cháy
  TelnetStream.println("!!! ALARM: FIRE/SMOKE DETECTED !!!"); 

  // Tạo hiệu ứng còi kêu tít tít
  if (millis() - prevAlarmMillis >= BEEP_INTERVAL) {
    prevAlarmMillis = millis();
    toggleState = !toggleState;
    digitalWrite(PIN_BUZZER, toggleState ? HIGH : LOW);
  }
}

void startCameraServer(); // Khai báo prototype (hàm này nằm trong thư viện camera example)

// ================= MAIN SETUP =================
void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(true);
  Serial.println();

  // 1. Setup Pins
  pinMode(PIN_SMOKE_SENSOR, INPUT_PULLUP);
  pinMode(PIN_FLAME_SENSOR, INPUT_PULLUP);
  pinMode(PIN_LED_ALARM, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_LED_ALARM, LOW);
  digitalWrite(PIN_BUZZER, LOW);

  // 2. Init Camera
  if (!initCamera()) {
    while (true) delay(1000); // Dừng nếu lỗi cam
  }

  // 3. Connect Wifi
  connectWiFi();
  TelnetStream.begin();

  // 4. Setup API URL
  // Tạo URL đầy đủ: http://192.168.27.55:8000/api/sensor/
  serverApiUrl = String("http://") + SERVER_IP + ":" + SERVER_PORT + "/api/sensor/";
  Serial.println("Server URL: " + serverApiUrl);

  // 5. Setup OTA
  ArduinoOTA.setHostname("ESP32-SmartCam");
  ArduinoOTA.begin();

  // 6. Start Streaming Server
  startCameraServer();
  
  Serial.printf("Camera Ready! Use 'http://%s' to connect\n", WiFi.localIP().toString().c_str());
}

// ================= MAIN LOOP =================
void loop() {
  // 1. Xử lý OTA
  ArduinoOTA.handle();

  // 2. Kiểm tra cảm biến (Ưu tiên cao nhất)
  bool isEmergency = (digitalRead(PIN_FLAME_SENSOR) == LOW) || (digitalRead(PIN_SMOKE_SENSOR) == LOW);

  if (isEmergency) {
    handleAlarm();
    // Tùy chọn: Gửi cảnh báo ngay lập tức ko cần chờ 5s?
    // if (millis() - lastSendTime > 1000) { sendDataToBackend(); lastSendTime = millis(); }
  } else {
    digitalWrite(PIN_LED_ALARM, LOW);
    digitalWrite(PIN_BUZZER, LOW);
  }

  // 3. Gửi dữ liệu định kỳ (Non-blocking)
  if (millis() - lastSendTime >= SEND_INTERVAL_MS) {
    lastSendTime = millis();
    sendDataToBackend();
  }
}