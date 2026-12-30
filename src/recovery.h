#pragma once
#include <Arduino.h>
#include <algorithm>
#include <ESP8266WiFi.h>
#include <Updater.h>
#include <ArduinoOTA.h>
extern "C" {
#include <user_interface.h>
}

namespace aap_recovery {
constexpr uint32_t BOOT_WINDOW_MS=30000u, SERVICE_WINDOW_MS=300000u, STABLE_MS=120000u;
constexpr uint32_t RTC_OFFSET=96, RTC_MAGIC=0x41415044u;
// Offset is in 32-bit words. Stay clear of eboot's RTC command area.
struct Record { uint32_t magic, faults, check; };
inline bool faultReset(uint32_t reason){return reason==REASON_WDT_RST||reason==REASON_EXCEPTION_RST||reason==REASON_SOFT_WDT_RST;}
inline uint32_t check(uint32_t faults){return RTC_MAGIC^faults^0x8e1c921bu;}
inline void store(uint32_t faults){Record r{RTC_MAGIC,faults,check(faults)};ESP.rtcUserMemoryWrite(RTC_OFFSET,reinterpret_cast<uint32_t*>(&r),sizeof(r));}
inline uint32_t bootFaults(){
  Record r{};const bool valid=ESP.rtcUserMemoryRead(RTC_OFFSET,reinterpret_cast<uint32_t*>(&r),sizeof(r))&&r.magic==RTC_MAGIC&&r.faults<=2&&r.check==check(r.faults);
  const auto* reset=ESP.getResetInfoPtr();
  const uint32_t count=reset&&faultReset(reset->reason)?((valid&&r.faults>=1)?2u:1u):0u;
  store(count);return count;
}
// Keep a spare sector and constrain payloads to the project image limit.
// The HTTP handler withholds the final byte until the full form is parsed.
constexpr uint32_t IMAGE_LIMIT=1044464u;
inline uint32_t stagingSpace(){const uint32_t space=ESP.getFreeSketchSpace();return space>4096u?(space-4096u)&~uint32_t(4095u):0u;}
inline uint32_t payloadLimit(uint32_t staging){return staging>4096u?std::min(IMAGE_LIMIT,staging-4096u):0u;}
}
