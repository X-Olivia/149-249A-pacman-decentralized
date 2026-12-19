#include <Arduino.h>
#include "esp_camera.h"
#include <WiFi.h>
#include "BlobDetector.h"
#include "UWB.h"


#define RX_PIN 14
#define TX_PIN 21

// 1: send CAM:/UWB: lines to the USB Serial Monitor (for testing without the robot)
// 0: send them over UART (Serial1) to the Pololu
#define DEBUG_TO_SERIAL_MONITOR 0
#if DEBUG_TO_SERIAL_MONITOR
  #define ROBOT_OUT Serial
#else
  #define ROBOT_OUT Serial1
#endif

// How often run mode grabs a frame and sends a blob reading (50 ms = 20 Hz)
#define DETECT_PERIOD_MS 50

// Press BOOT within this window after startup for tuning mode (WiFi + web UI)
#define TUNING_BUTTON_PIN 0   // BOOT button
#define TUNING_WINDOW_MS 2000
bool tuning_mode = false;

// ===========================
// Select camera model in board_config.h
// ===========================
#include "board_config.h"

// ===========================
// Enter your WiFi credentials
// ===========================
const char *ap_ssid = "pacman_cam";
const char *ap_password = "pacman_is_the_best";

void startCameraServer();
void setupLedFlash();

void load_camera_settings();

BlobDetector blob;
color_RGB565 BlobDetector::trackColor = color_RGB565(31, 0, 0); 
int BlobDetector::hThreshold = 20;
int BlobDetector::sThreshold = 20;
int BlobDetector::vThreshold = 20;
int BlobDetector::distThreshold = 25;
bool BlobDetector::mask = true;
bool BlobDetector::rectangle = true;

// Runs blob detection on one frame and, if a blob is found, sends its center
// and weight to the robot. Shared by run mode (loop) and the web stream.
void detect_and_send(camera_fb_t *fb){
  std::vector<Blob> currentBlobs;
  int heaviest_idx = blob.detectBlobs(fb, currentBlobs);
  if (heaviest_idx >= 0){
    float x = -1;
    float y = -1;
    Blob& heaviest = currentBlobs[heaviest_idx];
    heaviest.getCenter(x, y);
    ROBOT_OUT.printf("CAM:blob=%.2f,%.2f,%d\n", x, y, heaviest.weight);
  }
}

void setup_camera(camera_config_t* config){
  config->ledc_channel = LEDC_CHANNEL_0;
  config->ledc_timer = LEDC_TIMER_0;
  config->pin_d0 = Y2_GPIO_NUM;
  config->pin_d1 = Y3_GPIO_NUM;
  config->pin_d2 = Y4_GPIO_NUM;
  config->pin_d3 = Y5_GPIO_NUM;
  config->pin_d4 = Y6_GPIO_NUM;
  config->pin_d5 = Y7_GPIO_NUM;
  config->pin_d6 = Y8_GPIO_NUM;
  config->pin_d7 = Y9_GPIO_NUM;
  config->pin_xclk = XCLK_GPIO_NUM;
  config->pin_pclk = PCLK_GPIO_NUM;
  config->pin_vsync = VSYNC_GPIO_NUM;
  config->pin_href = HREF_GPIO_NUM;
  config->pin_sccb_sda = SIOD_GPIO_NUM;
  config->pin_sccb_scl = SIOC_GPIO_NUM;
  config->pin_pwdn = PWDN_GPIO_NUM;
  config->pin_reset = RESET_GPIO_NUM;
  config->xclk_freq_hz = 20000000;
  config->frame_size = FRAMESIZE_UXGA;
  // config->pixel_format = PIXFORMAT_JPEG;  // for streaming
  config->pixel_format = PIXFORMAT_RGB565; // for face detection/recognition
  config->grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  config->fb_location = CAMERA_FB_IN_PSRAM;
  config->jpeg_quality = 12;
  config->fb_count = 1;

  // if PSRAM IC present, init with UXGA resolution and higher JPEG quality
  //                      for larger pre-allocated frame buffer.
  if (config->pixel_format == PIXFORMAT_JPEG) {
    if (psramFound()) {
      config->jpeg_quality = 10;
      config->fb_count = 2;
      config->grab_mode = CAMERA_GRAB_LATEST;
    } else {
      // Limit the frame size when PSRAM is not available
      config->frame_size = FRAMESIZE_SVGA;
      config->fb_location = CAMERA_FB_IN_DRAM;
    }
  } else {
    // Best option for face detection/recognition
    config->frame_size = FRAMESIZE_240X240;
  #if CONFIG_IDF_TARGET_ESP32S3
      config->fb_count = 2;
  #endif
    // Always read the newest frame (since loop() samples at a slower rate)
    config->grab_mode = CAMERA_GRAB_LATEST;
    }

  #if defined(CAMERA_MODEL_ESP_EYE)
    pinMode(13, INPUT_PULLUP);
    pinMode(14, INPUT_PULLUP);
  #endif

    // camera init
    esp_err_t err = esp_camera_init(config);
    if (err != ESP_OK) {
      Serial.printf("CAM:err=Camera init failed with error 0x%x", err);
      return;
    }

    sensor_t *s = esp_camera_sensor_get();
    // initial sensors are flipped vertically and colors are a bit saturated
    if (s->id.PID == OV3660_PID) {
      s->set_vflip(s, 1);        // flip it back
      s->set_brightness(s, 1);   // up the brightness just a bit
      s->set_saturation(s, -2);  // lower the saturation
    }
    // drop down frame size for higher initial frame rate
    if (config->pixel_format == PIXFORMAT_JPEG) {
      s->set_framesize(s, FRAMESIZE_QVGA);
    }

  #if defined(CAMERA_MODEL_M5STACK_WIDE) || defined(CAMERA_MODEL_M5STACK_ESP32CAM)
    s->set_vflip(s, 1);
    s->set_hmirror(s, 1);
  #endif

  #if defined(CAMERA_MODEL_ESP32S3_EYE)
    s->set_vflip(s, 1);
  #endif

  // Setup LED FLash if LED pin is defined in camera_pins.h
  #if defined(LED_GPIO_NUM)
    setupLedFlash();
  #endif

  load_camera_settings();
}

void setup_wifi(){
  Serial.println("CAM:info=WiFi connecting");
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ap_ssid, ap_password);
  WiFi.setSleep(false);
  Serial.println("CAM:info=WiFi AP started");
}

// Polls the BOOT button for TUNING_WINDOW_MS after startup. The button
// must be pressed after reset.
bool tuning_button_pressed(){
  pinMode(TUNING_BUTTON_PIN, INPUT_PULLUP);
  Serial.println("CAM:info=press BOOT for tuning");
  uint32_t start = millis();
  while (millis() - start < TUNING_WINDOW_MS) {
    if (digitalRead(TUNING_BUTTON_PIN) == LOW) return true;
    delay(10);
  }
  return false;
}

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);

  // poll a bit for tuning mode
  tuning_mode = tuning_button_pressed();

  camera_config_t config; // must live in setup, otherwise overflow
  setup_camera(&config);

  if (tuning_mode) {
    setup_wifi();
    startCameraServer();
    Serial.println("CAM:info=tuning mode");
    Serial.print("CAM:ip=");
    Serial.print(WiFi.softAPIP());
    Serial.println();
  } else {
    blob.setMask(false);
    blob.setRectangle(false);
    uwb_setup();  // run mode only: WiFi is off, so less load on the 3.3 V supply
    Serial.println("CAM:info=run mode");
  }
}

void loop() {
  if (tuning_mode) {
    delay(10000); // web server uses camera
    return;
  }

  static uint32_t last = 0;
  uint32_t elapsed = millis() - last;
  if (elapsed < DETECT_PERIOD_MS) delay(DETECT_PERIOD_MS - elapsed);
  last = millis();

  // One complete UWB exchange (a few ms), done before the camera so camera
  // work can never land in the middle of a ranging exchange.
  float uwb_raw = 0, uwb_cm = 0;
  if (uwb_range(uwb_raw, uwb_cm)) {
    ROBOT_OUT.printf("UWB:%.1f\n", uwb_cm);
#if DEBUG_TO_SERIAL_MONITOR
    Serial.printf("  (raw %.1f cm)\n", uwb_raw);
#endif
  }

  camera_fb_t *fb = esp_camera_fb_get(); // newest frame (GRAB_LATEST)
  if (!fb) {
    Serial.println("Camera capture failed");
    delay(100);
    return;
  }
  detect_and_send(fb);
  esp_camera_fb_return(fb);
}
