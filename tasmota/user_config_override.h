#ifndef TMOTOR_USER_CONFIG_OVERRIDE_H
#define TMOTOR_USER_CONFIG_OVERRIDE_H

#ifdef TMOTOR_BASE_BUILD
#include "tmotor_hardware.h"
// Keep network, MQTT, OTA, web configuration, rules/timers and Berry upstream.
// No credentials, GPIO template, motor commands or automatic movements.
#undef MODULE
#define MODULE WEMOS
#undef FALLBACK_MODULE
#define FALLBACK_MODULE WEMOS

// OLED uses the current universal display driver, not the removed SSD1306 driver.
#define USE_DISPLAY
#define USE_UNIVERSAL_DISPLAY
#define USE_I2C
#include "tmotor_display.h"
#define USE_DS18x20
#define USE_BMP
#define USE_SHT3X
#undef USE_DISPLAY_LCD
#undef USE_DISPLAY_MATRIX
#undef USE_DISPLAY_SEVENSEG

// Omit unrelated device families; retain upstream files for future rebases.
#undef USE_A4988_STEPPER
#undef USE_WIZMOTE
#undef USE_TASMESH
#undef USE_LIGHT
#undef USE_AC_ZERO_CROSS_DIMMER
#undef USE_MY92X1
#undef USE_SM16716
#undef USE_SM2135
#undef USE_SM2335
#undef USE_BP1658CJ
#undef USE_BP5758D
#undef USE_SONOFF_L1
#undef USE_ELECTRIQ_MOODL
#undef USE_LIGHT_PALETTE
#undef USE_LIGHT_VIRTUAL_CT
#undef USE_DGR_LIGHT_SEQUENCE
#undef USE_WS2812
#undef USE_IR_REMOTE
#undef USE_IR_RECEIVE
#undef USE_SONOFF_RF
#undef USE_RF_FLASH
#undef USE_SONOFF_SC
#undef USE_TUYA_MCU
#undef USE_ARMTRONIX_DIMMERS
#undef USE_PS_16_DZ
#undef USE_SONOFF_IFAN
#undef USE_ARILUX_RF
#undef USE_SHUTTER
#undef USE_DEEPSLEEP
#undef USE_EXS_DIMMER
#undef USE_DEVICE_GROUPS
#undef USE_PWM_DIMMER
#undef USE_SONOFF_D1
#undef USE_SHELLY_DIMMER
#undef USE_ENERGY_SENSOR
#undef USE_SERIAL_BRIDGE
#undef USE_DOMOTICZ
#undef USE_EMULATION
#undef USE_EMULATION_HUE
#undef USE_EMULATION_WEMO
#endif

#endif
