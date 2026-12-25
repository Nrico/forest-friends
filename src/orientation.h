#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <math.h>

namespace orientation {
static uint8_t address = 0;
static float ax, ay, az, ux=0, uy=-1, rx=1, ry=0;
static bool sampled=false;
static int rotation=0, candidate=0;
static uint32_t candidateAt=0, lastRead=0;
static bool read(uint8_t reg, uint8_t* data, size_t n) {
  Wire.beginTransmission(address); Wire.write(reg);
  if (Wire.endTransmission(false)) return false;
  if (Wire.requestFrom(address, (uint8_t)n) != n) return false;
  for(size_t i=0;i<n;++i) data[i]=Wire.read();
  return true;
}
static bool write(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address); Wire.write(reg); Wire.write(value);
  return Wire.endTransmission()==0;
}
static void save() {
  Preferences p; p.begin("wild-rotate",false);
  p.putFloat("ux",ux); p.putFloat("uy",uy);
  p.putFloat("rx",rx); p.putFloat("ry",ry); p.end();
}
static void begin() {
  Wire.begin(12,11,400000); Wire.setTimeOut(10);
  uint8_t id=0;
  for(uint8_t a: {uint8_t(0x6a),uint8_t(0x6b)}) {
    address=a; if(read(0,&id,1) && id==0x05) break; address=0;
  }
  if(!address) { Serial.println("IMU not found; rotation disabled"); return; }
  bool ok=write(0x60,0xff); delay(100);
  ok=write(2,0x40)&&ok; // address auto-increment
  ok=write(8,0)&&ok; // disable before configuring
  ok=write(3,0x34)&&ok; // +/-16g, 500 Hz (WEMOS FastIMU configuration)
  ok=write(4,0x74)&&ok; // gyro +/-2000 dps
  ok=write(6,0x55)&&ok; // low-pass filters (~26 Hz)
  ok=write(8,0x03)&&ok; // accelerometer and gyro
  if(!ok) {address=0; Serial.println("IMU configuration failed"); return;}
  Preferences p; p.begin("wild-rotate",false);
  ux=p.getFloat("ux",0); uy=p.getFloat("uy",-1);
  rx=p.getFloat("rx",1); ry=p.getFloat("ry",0); p.end();
  Serial.printf("IMU ready at 0x%02x; automatic rotation enabled\n",address);
}
static void calibrate(bool rightEdgeDown) {
  float n=hypotf(ax,ay);
  if(!sampled || n<0.5f) {Serial.println("Hold screen upright to calibrate"); return;}
  if(rightEdgeDown) {
    if(fabsf((ax*ux+ay*uy)/n)>0.35f) {Serial.println("Turn board a quarter turn from calibrated upright first"); return;}
    // Use the measured handedness but keep the screen axes exactly perpendicular.
    float sign=(-ax*uy+ay*ux)>0 ? 1.f : -1.f;
    rx=sign*uy; ry=-sign*ux;
  } // acceleration points away from gravity
  else {ux=ax/n; uy=ay/n; rx=-uy; ry=ux;}
  save();
  Serial.printf("Rotation calibrated %s: up %.3f %.3f, right %.3f %.3f\n",rightEdgeDown?"right edge down":"upright",ux,uy,rx,ry);
}
static void poll() {
  if(!address || millis()-lastRead<40) return;
  lastRead=millis(); uint8_t b[6];
  if(!read(0x35,b,6)) {candidateAt=millis(); return;}
  float x=(int16_t)(b[0]|(uint16_t(b[1])<<8))/2048.f;
  float y=(int16_t)(b[2]|(uint16_t(b[3])<<8))/2048.f;
  float z=(int16_t)(b[4]|(uint16_t(b[5])<<8))/2048.f;
  if(!sampled) {ax=x; ay=y; az=z; sampled=true;}
  ax+=0.25f*(x-ax); ay+=0.25f*(y-ay); az+=0.25f*(z-az);
  float norm=sqrtf(x*x+y*y+z*z);
  float up=ax*ux+ay*uy, right=ax*rx+ay*ry;
  float u=fabsf(up), r=fabsf(right);
  if(norm<0.75f || norm>1.25f || fmaxf(u,r)<0.55f || fmaxf(u,r)<1.45f*fminf(u,r)) {
    candidateAt=millis(); return;
  }
  // Rotation is clockwise in display coordinates. Feet point towards gravity.
  int next=u>r ? (up>0?0:2) : (right>0?1:3);
  if(next!=candidate) {candidate=next; candidateAt=millis();}
  if(candidate!=rotation && millis()-candidateAt>450) {
    rotation=candidate;
    Serial.printf("Screen rotation %d degrees; accel %.2f %.2f %.2f g\n",rotation*90,ax,ay,az);
  }
}
static void status() { for(uint8_t reg: {uint8_t(0),uint8_t(2),uint8_t(3),uint8_t(8),uint8_t(0x2e),uint8_t(0x35),uint8_t(0x36)}) {uint8_t v=0; bool ok=read(reg,&v,1); Serial.printf("reg %02x = %02x ok %d\n",reg,v,ok); } Serial.printf("IMU accel %.3f %.3f %.3f g, rotation %d\n",ax,ay,az,rotation*90);}
}
