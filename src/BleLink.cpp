#include "BleLink.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <freertos/queue.h>

// Te same UUID co w aplikacji (constants/bluetooth.ts)
#define SERVICE_UUID "4fafc201-1fb5-459e-8fcc-c5c9c331914b"
#define CHARACTERISTIC_UUID "beb5483e-36e1-4688-b7f5-ea07361b26a8"

namespace {
volatile bool isConnected = false;
bool wasConnected = false;
uint32_t advertiseAtMs = 0;
QueueHandle_t commands = nullptr;
BLEServer* server = nullptr;
BLECharacteristic* characteristic = nullptr;

void handleCommand(String value) {
  value.trim();
  BleCommand c;
  if (value == "START") c.type = BleCommand::Start;
  else if (value == "STOP") c.type = BleCommand::Stop;
  else if (value == "TARE") c.type = BleCommand::Tare;
  else if (value == "INFO") c.type = BleCommand::Info;
  else if (value == "LIST") c.type = BleCommand::List;
  else if (value == "SYNC") c.type = BleCommand::Sync;
  else if (value.startsWith("RATE:")) c.type = BleCommand::Rate;
  else if (value.startsWith("TIME:")) {
    c.type = BleCommand::Time;
    c.unixMs = strtoll(value.c_str() + 5, nullptr, 10);
  } else if (value.startsWith("GET:")) {
    c.type = BleCommand::Get;
    char* end = nullptr;
    c.uid = strtoul(value.c_str() + 4, &end, 16);
    if (end && *end == ':') c.from = strtoul(end + 1, nullptr, 10);
  } else if (value.startsWith("DONE:")) {
    c.type = BleCommand::Done;
    c.uid = strtoul(value.c_str() + 5, nullptr, 16);
  } else if (value.startsWith("GETSUM:")) {
    c.type = BleCommand::GetSummary;
    c.uid = strtoul(value.c_str() + 7, nullptr, 16);
  } else if (value.startsWith("DEL:")) {
    c.type = BleCommand::Delete;
    c.uid = strtoul(value.c_str() + 4, nullptr, 16);
  } else if (value == "MODE:DEV" || value == "MODE:USER") {
    c.type = BleCommand::Mode;
    c.dev = value == "MODE:DEV";
  } else {
    return;
  }
  xQueueSend(commands, &c, 0);
}

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override {
    isConnected = true;
    Serial.println("[BLE] telefon połączony");
  }
  void onDisconnect(BLEServer*) override {
    isConnected = false;
    Serial.println("[BLE] telefon rozłączony");
  }
};

class CharacteristicCallbacks : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override { handleCommand(String(c->getValue().c_str())); }
};
}  // namespace

void BleLink::begin(const char* name) {
  commands = xQueueCreate(12, sizeof(BleCommand));
  BLEDevice::init(name);
  // Telefon negocjuje MTU; ESP musi pozwolić na ramki większe niż domyślne 20 B
  BLEDevice::setMTU(517);
  server = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService* service = server->createService(SERVICE_UUID);
  characteristic = service->createCharacteristic(
      CHARACTERISTIC_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_WRITE);
  characteristic->setCallbacks(new CharacteristicCallbacks());
  service->start();
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.printf("[BLE] rozgłaszam jako \"%s\"\n", name);
}

bool BleLink::connected() const { return isConnected; }

bool BleLink::take(BleCommand& out) { return commands && xQueueReceive(commands, &out, 0) == pdTRUE; }

void BleLink::sendText(const String& text) {
  sendFrame(reinterpret_cast<const uint8_t*>(text.c_str()), text.length());
}

void BleLink::sendFrame(const uint8_t* data, size_t len) {
  if (!isConnected) return;
  characteristic->setValue(const_cast<uint8_t*>(data), len);
  characteristic->notify();
}

void BleLink::maintain() {
  if (!isConnected && wasConnected) advertiseAtMs = millis() + 300;  // stos BLE musi domknąć połączenie
  wasConnected = isConnected;
  if (advertiseAtMs != 0 && static_cast<int32_t>(millis() - advertiseAtMs) >= 0) {
    advertiseAtMs = 0;
    if (!isConnected) server->startAdvertising();
  }
}
