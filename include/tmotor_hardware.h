#ifndef TMOTOR_HARDWARE_H
#define TMOTOR_HARDWARE_H

// Provisional board value, not a measured value. T-Motor schematic 2024-11-26:
// R7/R8 = 120 mOhm / 1 W / 2012 at BRB/BRA. Factory example uses 0.11 Ohm.
// Override centrally here or with -DTMOTOR_R_SENSE_OHM for another revision.
// Provisional user-requested test parameters only. Not a motor enable approval.
#ifndef TMOTOR_R_SENSE_OHM
#define TMOTOR_R_SENSE_OHM 0.12f
#endif
#ifndef TMOTOR_TEST_RUN_RMS_MA
#define TMOTOR_TEST_RUN_RMS_MA 200
#endif
#ifndef TMOTOR_TEST_HOLD_RMS_MA
#define TMOTOR_TEST_HOLD_RMS_MA 100
#endif
#ifndef TMOTOR_TEST_MICROSTEPS
#define TMOTOR_TEST_MICROSTEPS 16
#endif
// No default UART address: every diagnostic invocation must supply 0..3.
#define TMOTOR_UART_RX 26
#define TMOTOR_UART_TX 27
#define TMOTOR_STEP 23
#define TMOTOR_DIR 18
#define TMOTOR_ENABLE 2

#endif
