#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
// Recursive so display render can call its update helpers.
namespace Sync {
extern SemaphoreHandle_t spi, scan, log;
bool begin();
class Guard {
 SemaphoreHandle_t m;
 public:
 explicit Guard(SemaphoreHandle_t mutex):m(mutex){if(m)xSemaphoreTakeRecursive(m,portMAX_DELAY);}
 ~Guard(){if(m)xSemaphoreGiveRecursive(m);}
 Guard(const Guard&)=delete;
 Guard& operator=(const Guard&)=delete;
};
}
