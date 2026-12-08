#include <Arduino.h>
#include "esp_camera.h"
#include <WiFi.h>
#include "BlobDetector.h"


#define RX_PIN 14
#define TX_PIN 21

#define CAPTURE_BUTTON_PIN 0     // BOOT button
#define PATCH_HALF 12            // samples a 24 x 24 px patch at the image center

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
// Calibration that detected the orange plush pumpkin in the earlier working
// sketch (blob_detector_driving.ino). Note: the constructor clamps to 5-6-5
// (R<=31), so this is really (31, 55, 15) -> h~47 s~51 v~62, which is how this
// camera sees the pumpkin. Use the BOOT button to re-capture if lighting changes.
color_RGB565 BlobDetector::trackColor = color_RGB565(120, 55, 15);
int BlobDetector::hThreshold = 20;
int BlobDetector::sThreshold = 20;
int BlobDetector::vThreshold = 20;
int BlobDetector::distThreshold = 25;
bool BlobDetector::mask = true;
bool BlobDetector::rectangle = true;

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
    // Always hand back the newest frame: while the robot spins, an old frame
    // would give the blob at the wrong heading.
    config->grab_mode = CAMERA_GRAB_LATEST;
  #if CONFIG_IDF_TARGET_ESP32S3
      config->fb_count = 2;
  #endif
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

void setup() {
  Serial.begin(115200);
  Serial1.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);

  camera_config_t config; // must live in setup, otherwise overflow
  setup_camera(&config);
  setup_wifi();
  startCameraServer();

  pinMode(CAPTURE_BUTTON_PIN, INPUT_PULLUP);

  Serial.printf("CAM:info=target h=%d s=%d v=%d  thr h=%d s=%d v=%d\n",
                BlobDetector::trackColor.h, BlobDetector::trackColor.s, BlobDetector::trackColor.v,
                BlobDetector::hThreshold, BlobDetector::sThreshold, BlobDetector::vThreshold);

  Serial1.print("CAM:ip=");
  Serial1.print(WiFi.softAPIP());
  Serial1.println();
}

extern volatile bool g_stream_active;  // defined in app_httpd.cpp

// ---------------- color capture with the BOOT button ----------------
// Hold the pumpkin so it fills the middle of the camera view, then press BOOT.
// The average color of the center patch becomes the new target color.
// To keep it after a reboot, open 192.168.4.1 and press "Save Settings".

// Average RGB565 (5-6-5) of the center patch. Must run BEFORE detectBlobs,
// because detectBlobs paints matched pixels when the mask is on.
static color_RGB565 center_patch_color(camera_fb_t *fb) {
  const uint16_t *px = reinterpret_cast<const uint16_t *>(fb->buf);
  int cx = fb->width / 2, cy = fb->height / 2;
  long sr = 0, sg = 0, sb = 0, n = 0;
  for (int y = cy - PATCH_HALF; y < cy + PATCH_HALF; ++y) {
    for (int x = cx - PATCH_HALF; x < cx + PATCH_HALF; ++x) {
      color_RGB565 c(px[y * fb->width + x]);
      sr += c.r; sg += c.g; sb += c.b; ++n;
    }
  }
  return color_RGB565((int)(sr / n), (int)(sg / n), (int)(sb / n));
}

static bool capture_pressed() {
  static bool was_down = false;
  static uint32_t last_change = 0;
  bool down = digitalRead(CAPTURE_BUTTON_PIN) == LOW;
  if (down != was_down && millis() - last_change > 50) {
    was_down = down;
    last_change = millis();
    return down;                 // true once, on press
  }
  return false;
}

// Run blob detection continuously so the robot gets CAM:blob lines even when
// no browser has the stream open. While the stream is open, stream_handler
// sends them instead and this loop just waits.
void loop() {
  if (g_stream_active) {
    delay(50);
    return;
  }

  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    delay(10);
    return;
  }

  // Once a second, show what color the camera sees at the center (USB only),
  // so you can compare it with the target.
  static uint32_t last_center_print = 0;
  bool want_center = millis() - last_center_print > 1000;
  bool capture = capture_pressed();
  if (want_center || capture) {
    color_RGB565 c = center_patch_color(fb);
    if (want_center) {
      last_center_print = millis();
      Serial.printf("CAM:info=center h=%d s=%d v=%d | target h=%d s=%d v=%d\n",
                    c.h, c.s, c.v,
                    BlobDetector::trackColor.h, BlobDetector::trackColor.s, BlobDetector::trackColor.v);
    }
    if (capture) {
      BlobDetector::trackColor = c;
      Serial.printf("CAM:info=CAPTURED target rgb565=(%d,%d,%d) h=%d s=%d v=%d\n",
                    c.r, c.g, c.b, c.h, c.s, c.v);
    }
  }

  std::vector<Blob> currentBlobs;
  int heaviest_idx = blob.detectBlobs(fb, currentBlobs);
  if (heaviest_idx >= 0 && heaviest_idx < (int)currentBlobs.size()) {
    float x = -1, y = -1;
    Blob &heaviest = currentBlobs[heaviest_idx];
    heaviest.getCenter(x, y);
    Serial1.printf("CAM:blob=%.2f,%.2f,%d\n", x, y, heaviest.weight);
    Serial.printf("CAM:blob=%.2f,%.2f,%d\n", x, y, heaviest.weight);   // same line on USB for debugging
  } else {
    Serial1.print("CAM:blob=-1,-1,0\n");
    Serial.print("CAM:blob=-1,-1,0\n");
  }
  esp_camera_fb_return(fb);
}
