/*
 * BLE -> UART bridge for an ESP32-C3 SuperMini on the robot.
 *
 * Each BLE write is forwarded to the robot as one "BT:<text>\n" line, which
 * UART.lf routes to bt_out.
 *
 * Uses the HM-10's service/characteristic UUIDs (FFE0/FFE1), so
 * bluetooth_scan.py works as-is once its NAME matches BLE_NAME.
 *
 * Wiring: ESP32 TX (GPIO21) -> Pico GP29, GND -> GND.
 */
#include <BLEDevice.h>
#include <BLEServer.h>

#define BLE_NAME "pacman_bt"
#define SERVICE_UUID        "0000ffe0-0000-1000-8000-00805f9b34fb"
#define CHARACTERISTIC_UUID "0000ffe1-0000-1000-8000-00805f9b34fb"

#define RX_PIN 20
#define TX_PIN 21
#define ROBOT_BAUD 9600

class ForwardToRobot : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String text = c->getValue();
    text.trim();
    if (text.length() == 0) return;
    Serial1.print("BT:");
    Serial1.print(text);
    Serial1.print('\n');
    Serial.printf("to robot: %s\n", text.c_str());
  }
};

void setup() {
  Serial.begin(115200);  // USB, for debugging
  Serial1.begin(ROBOT_BAUD, SERIAL_8N1, RX_PIN, TX_PIN);

  BLEDevice::init(BLE_NAME);
  BLEServer *server = BLEDevice::createServer();
  server->advertiseOnDisconnect(true);  // let the laptop reconnect

  BLEService *service = server->createService(SERVICE_UUID);
  BLECharacteristic *characteristic = service->createCharacteristic(
      CHARACTERISTIC_UUID,
      BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR |
      BLECharacteristic::PROPERTY_NOTIFY);
  characteristic->setCallbacks(new ForwardToRobot());
  service->start();

  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  BLEDevice::startAdvertising();
  Serial.println("Advertising as " BLE_NAME);
}

void loop() {
  delay(1000);
}
