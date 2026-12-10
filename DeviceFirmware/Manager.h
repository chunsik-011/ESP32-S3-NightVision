#pragma once
#include <Adafruit_GFX.h>
#include <BLEDevice.h>
#include <BLESecurity.h>
#include <atomic>
#include <esp_mac.h>

#include "Capture.h"
namespace manager {
constexpr char serviceId[] = "69510c00-2773-41bc-9ca1-69398d06922a";
constexpr char stateId[] = "69510c01-2773-41bc-9ca1-69398d06922a";
constexpr char commandId[] = "69510c02-2773-41bc-9ca1-69398d06922a";
BLECharacteristic *state, *extendedState;
BLEAdvertising *advert;
QueueHandle_t commands;
std::atomic<bool> connected{false}, advertiseAgain{false};
std::atomic<uint32_t> showPinUntil{0};
String name;
char id[13];
uint8_t mac[6];
bool fps = true, hud = false, funMode = false;
GFXcanvas1 marks(96, 16), pairing(84, 10);
uint32_t pin;
uint32_t lastHeading=0;
void updateHeading(int degrees) {
  lastHeading=millis();marks.fillScreen(0);
  const char *dirs[]={"N","NE","E","SE","S","SW","W","NW"};
  marks.setCursor(19,0);marks.printf("%s %03d",dirs[((degrees+22)/45)%8],degrees);
  marks.drawFastHLine(0,15,96,1);
  for(int x=0;x<96;++x){
    int bearing=(degrees+x-48+360)%360;
    if(bearing%5==0)marks.drawFastVLine(x,bearing%15?13:10,bearing%15?3:6,1);
  }
  marks.drawFastVLine(48,8,8,1);
}
struct Command { char data[20]; };

class Connection : public BLEServerCallbacks {
  void onConnect(BLEServer *) override { connected = true; }
  void onDisconnect(BLEServer *) override {
    capture::phase.store(capture::idle);
    connected = false; showPinUntil = 0; advertiseAgain = true;
  }
};
class Security : public BLESecurityCallbacks {
  void onPassKeyNotify(uint32_t) override { showPinUntil = millis() + 45000; }
  uint32_t onPassKeyRequest() override { showPinUntil = millis() + 45000; return pin; }
  bool onSecurityRequest() override { return true; }
  bool onConfirmPIN(uint32_t) override { return false; }
  void onAuthenticationComplete(ble_gap_conn_desc *) override { showPinUntil = 0; }
};
class Writes : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String s = c->getValue();
    if (!s.length() || s.length() >= sizeof(Command::data) || strlen(s.c_str()) != s.length()) return;
    Command command{};
    memcpy(command.data,s.c_str(),s.length());
    xQueueSend(commands,&command,0);
  }
};
void publish() {
  // Fixed fields followed by the UTF-8 name. A successful read confirms the applied state.
  auto sensor = esp_camera_sensor_get();
  String camera = sensor && sensor->id.PID == OV2640_PID ? "OV2640" : "?";
  String prefix=String(id)+"|"+ESP.getChipModel()+"|0.3.0|"+camera+"|"+
    String(screenRotation)+"|"+String(int(fps))+"|"+String(int(hud))+"|"; 
  state->setValue(prefix+name);
  extendedState->setValue(prefix+String(int(funMode))+"|"+name);
}
void advertise() {
  BLEAdvertisementData primary, response;
  primary.setFlags(0x06);
  primary.setCompleteServices(BLEUUID(serviceId));
  uint8_t identity[8]={0xff,0xff};
  memcpy(identity+2,mac,6);
  primary.setManufacturerData(String((const char*)identity,sizeof(identity)));
  response.setName(name);
  advert->setAdvertisementData(primary);
  advert->setScanResponseData(response);
  advert->start();
}
void begin() {
  esp_efuse_mac_get_default(mac);
  snprintf(id,sizeof(id),"%02X%02X%02X%02X%02X%02X",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
  name = rotationPreferences.getString("bleName",String("NV-")+String(id+6));
  fps = rotationPreferences.getBool("fpsVisible",true);
  funMode=rotationPreferences.getBool("neon",false);
  hud = rotationPreferences.getBool("demoHud",false);
  marks.setTextColor(1); marks.setCursor(36,0); marks.print("DEMO");
  marks.drawFastHLine(0,14,96,1);
  for(int x=0;x<96;x+=6) marks.drawFastVLine(x,x%24?11:8,x%24?4:7,1);
  pin = 100000 + esp_random()%900000;
  pairing.setTextColor(1); pairing.setCursor(0,1); pairing.printf("BLE %06lu",(unsigned long)pin);
  commands=xQueueCreate(4,sizeof(Command));
  if (!commands || !BLEDevice::init(name)) { Serial.println("BLE_INIT_ERROR"); return; }
  BLEDevice::setSecurityCallbacks(new Security());
  BLEDevice::setMTU(185);
  static BLESecurity security;
  BLESecurity::setForceAuthentication(false);
  BLESecurity::setAuthenticationMode(true,true,true);
  BLESecurity::setCapability(ESP_IO_CAP_OUT);
  BLESecurity::setPassKey(true,pin);
  auto server=BLEDevice::createServer(); server->setCallbacks(new Connection());
  auto svc=server->createService(serviceId);
  state=svc->createCharacteristic(stateId,BLECharacteristic::PROPERTY_READ);
  extendedState=svc->createCharacteristic("69510c04-2773-41bc-9ca1-69398d06922a",BLECharacteristic::PROPERTY_READ);
  auto cmd=svc->createCharacteristic(commandId,BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_ENC | BLECharacteristic::PROPERTY_WRITE_AUTHEN);

  capture::pixels=(uint8_t*)ps_malloc(capture::bytes);
  auto photo=svc->createCharacteristic("69510c03-2773-41bc-9ca1-69398d06922a",BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_READ_ENC | BLECharacteristic::PROPERTY_READ_AUTHEN | BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_ENC | BLECharacteristic::PROPERTY_WRITE_AUTHEN);
  photo->setCallbacks(new capture::Transfer());
  cmd->setCallbacks(new Writes());
  publish(); svc->start(); advert=BLEDevice::getAdvertising(); advertise();
}
void poll() {
  if (!state) return;
  if (advertiseAgain.exchange(false)) { lastHeading=0; advertise(); }
  Command c{};
  if (!xQueueReceive(commands,&c,0)) return;
  String s(c.data), value=s.substring(1);
  if(s.length()==4 && s[0]=='A' && isDigit(s[1]) && isDigit(s[2]) && isDigit(s[3])){
    int degrees=value.toInt();if(connected && hud && degrees<360)updateHeading(degrees);
    return;
  }
  if (!rotationStorageReady) return;
  if(s[0]=='N' && value.length() && value.length()<=18) {
    for(size_t i=0;i<value.length();++i) if((uint8_t)value[i]<32) return;
    if(rotationPreferences.putString("bleName",value)) name=value;
  } else if(s.length()==2 && s[0]=='R' && s[1]>='0' && s[1]<='3') {
    uint8_t next=s[1]-'0';
    if(display.setScreenRotation(next)) {
      if(rotationPreferences.putUChar("rotation",next)) screenRotation=next;
      else display.setScreenRotation(screenRotation);
    }
  } else if(s.length()==2 && (s[1]=='0'||s[1]=='1')) {
    bool enabled=s[1]=='1';
    if(s[0]=='F' && rotationPreferences.putBool("fpsVisible",enabled)) fps=enabled;
    if(s[0]=='E' && rotationPreferences.putBool("neon",enabled))funMode=enabled;
    if(s[0]=='H' && rotationPreferences.putBool("demoHud",enabled)) hud=enabled;
  }
  publish();
}
}






