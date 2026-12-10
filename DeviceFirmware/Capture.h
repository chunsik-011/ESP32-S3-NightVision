#pragma once
// BLE owns requests and replies. The render task owns all pixel writes.
namespace capture {
constexpr int side=240;
constexpr size_t bytes=side*side*2;
enum Phase { idle, requested, writing, ready };
std::atomic<int> phase{idle};
uint8_t *pixels=nullptr;
bool startFrame() {
  int expected=requested;
  if(!phase.compare_exchange_strong(expected,writing)) return false;
  memset(pixels,0,bytes);
  return true;
}
void finishFrame() {
  int expected=writing;
  phase.compare_exchange_strong(expected,ready);
}
class Transfer : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String request=c->getValue();
    uint8_t error=0xff;
    if(request=="START" && pixels && phase.load()!=writing) {
      phase.store(requested);
      uint8_t wait=0; c->setValue(&wait,1); return;
    }
    if(request.length()==6 && request[0]=='P') {
      char *end=nullptr;
      unsigned long offset=strtoul(request.c_str()+1,&end,16);
      if(!*end && offset<bytes) {
        if(phase.load()==ready) {
          uint8_t packet[164];
          packet[0]=1; packet[1]=offset>>16; packet[2]=offset>>8; packet[3]=offset;
          size_t count=std::min<size_t>(sizeof(packet)-4,bytes-offset);
          memcpy(packet+4,pixels+offset,count);
          c->setValue(packet,count+4);return;
        }
        if(phase.load()!=idle){uint8_t wait=0;c->setValue(&wait,1);return;}
      }
    }
    c->setValue(&error,1);
  }
};
}

