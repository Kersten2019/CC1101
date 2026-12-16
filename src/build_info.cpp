#include "build_info.h"
#include "build_info_generated.h"
#include <esp_system.h>
#include <esp_chip_info.h>
#include <esp_ota_ops.h>
#include <sdkconfig.h>

namespace BuildInfo {
static const char* resetName(esp_reset_reason_t reason) {
  switch(reason) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_EXT: return "EXT";
    case ESP_RST_SW: return "SW";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_SDIO: return "SDIO";
    default: return "UNKNOWN";
  }
}
String report(const char* version) {
  esp_chip_info_t chip;
  esp_chip_info(&chip);
  esp_reset_reason_t reason=esp_reset_reason();
  const esp_partition_t* app=esp_ota_get_running_partition();
  String result;
  result.reserve(512);
  result+="RESET reason="+String(resetName(reason))+" ("+String((int)reason)+")\n";
  result+="HW target="+String(CONFIG_IDF_TARGET)+" revision="+String(ESP.getChipRevision())+" cores="+String(chip.cores)+" cpu="+String(ESP.getCpuFreqMHz())+" MHz configured="+String(F_CPU/1000000UL)+" MHz\n";
  result+="HW flash="+String(ESP.getFlashChipSize())+" bytes\n";
  result+="HW PSRAM="+String(ESP.getPsramSize())+" bytes\n";
  if(app)result+="FW partition="+String(app->label)+" size="+String(app->size)+" bytes\n";
  result+="FW BUILD version=v"+String(version)+"-g"+FW_GIT_COMMIT;
  if(String(FW_GIT_STATE)=="dirty")result+="-dirty";
  result+=" branch="+String(FW_GIT_BRANCH)+" commit="+FW_GIT_COMMIT+" state="+FW_GIT_STATE+"\n";
  result+="FW BUILD date="+String(FW_BUILD_DATE)+" time="+FW_BUILD_TIME+" IDF="+esp_get_idf_version()+"\n";
  return result;
}
}
