#pragma once

// DWM3000EVB UWB ranging for the ESP32-S3 CAM ghosts.
// Ported from firmware/UWB src/Tag/main_tag_edit.

#define UWB_ROLE_TAG    1
#define UWB_ROLE_ANCHOR 2
#define UWB_ROLE UWB_ROLE_TAG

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

// Starts the UWB task on core 1 (same priority as loop()). It sends UWB:<cm> lines.
void uwb_start_task();
