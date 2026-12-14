#pragma once

// DWM3000EVB tag (initiator) for the ESP32-S3 CAM ghost.
// Ported from firmware/UWB src/Tag/main_tag_edit (BLE, WiFi and Serial1 removed).

// Wiring: ESP32-S3 CAM GPIO -> DWM3000EVB Arduino header
#define UWB_PIN_SCK  41  // D13 SPI CLK
#define UWB_PIN_MISO 40  // D12 SPI MISO
#define UWB_PIN_MOSI 39  // D11 SPI MOSI
#define UWB_PIN_CS   38  // D10 SPI CSn
#define UWB_PIN_RST  1   // D7  RSTn (set to -1 if not wired)

#define UWB_TAG_ID    10
#define UWB_ANCHOR_ID 1

// Initializes SPI and the DW3000. Returns false if the chip can't be reached;
// the camera keeps working either way.
bool uwb_setup();

// Runs one complete double-sided ranging exchange with the anchor
// (Poll -> Response -> Final -> Report), blocking for at most a few ms.
// On success, writes the raw and median-filtered distances in cm and returns true.
bool uwb_range(float &raw_cm, float &filtered_cm);
