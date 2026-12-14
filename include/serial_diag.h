#pragma once
#include "dht_sensor.h"
#include "scentinel_types.h"

void diag_print_banner(const char* profile_id, bool verified);
void diag_print_help();
void diag_print_table_header();
void diag_print_channel(const MqConfig& cfg, const MqReading& r);
void diag_print_dht(bool valid, float t, float h, const char* detail);
void diag_print_adc(const AdcDeviceConfig& dev, bool ok, const char* gain_note,
                    uint16_t fsr_mv, uint16_t sps, uint8_t averaging,
                    uint16_t vdd_mv);
void diag_print_actuator(const char* name, bool ready, const char* reason,
                         bool state, const char* source);
void diag_print_uptime(uint32_t uptime_ms);
void diag_print_csv_header();
void diag_print_csv_row(uint32_t uptime_ms, const MqReading* rs, uint8_t n,
                        const DhtSample& dht, bool pump_on);
