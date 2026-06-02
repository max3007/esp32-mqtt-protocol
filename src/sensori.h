#ifndef SENSORI_H
#define SENSORI_H
#include <ArduinoJson.h>

void setupSensori();
void setLedAlarm();
void setAlarmVal(DynamicJsonDocument data);
DynamicJsonDocument SensorValue();

#endif