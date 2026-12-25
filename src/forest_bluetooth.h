#pragma once
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include "meadow.h"
namespace forestBluetooth {
static const char* serviceId="c1a0f001-7e52-4a37-b6a9-465246524e44";
static const char* stateId="c1a0f002-7e52-4a37-b6a9-465246524e44";
static BLECharacteristic* state=nullptr;
static volatile bool connected=false,restart=false;
static uint32_t lastUpdate=0;
struct Callbacks:BLEServerCallbacks {
 void onConnect(BLEServer*) override {connected=true;Serial.println("Forest Friends BLE connected");}
 void onDisconnect(BLEServer*) override {connected=false;restart=true;Serial.println("Forest Friends BLE disconnected");}
};
static void begin(){
 BLEDevice::init("Forest Friends");
 BLEServer* server=BLEDevice::createServer();server->setCallbacks(new Callbacks());
 BLEService* service=server->createService(serviceId);
 state=service->createCharacteristic(stateId,BLECharacteristic::PROPERTY_READ|BLECharacteristic::PROPERTY_NOTIFY);
 state->addDescriptor(new BLE2902());
 uint8_t data[8];meadowAudioState(data);state->setValue(data,8);
 service->start();
 BLEAdvertising* adv=BLEDevice::getAdvertising();
 BLEAdvertisementData primary;primary.setFlags(0x06);primary.setCompleteServices(BLEUUID(serviceId));
 BLEAdvertisementData response;response.setName("Forest Friends");
 adv->setAdvertisementData(primary);adv->setScanResponseData(response);
 adv->setMinInterval(160);adv->setMaxInterval(240);adv->start();
 Serial.println("Forest Friends BLE advertising; scene notifications every second");
}
static void poll(){
 if(restart){restart=false;BLEDevice::startAdvertising();}
 if(millis()-lastUpdate<1000)return;lastUpdate=millis();
 uint8_t data[8];meadowAudioState(data);state->setValue(data,8);
 if(connected)state->notify();
}
}
