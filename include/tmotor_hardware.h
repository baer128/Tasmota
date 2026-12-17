#ifndef TMOTOR_HARDWARE_H
#define TMOTOR_HARDWARE_H

// Provisional board value, not a measured value. T-Motor schematic 2024-11-26:
// R7/R8 = 120 mOhm / 1 W / 2012 at BRB/BRA. Factory example uses 0.11 Ohm.
// Override centrally here or with -DTMOTOR_R_SENSE_OHM for another revision.
// No default motor current: motor specifications and board checks are pending.
#ifndef TMOTOR_R_SENSE_OHM
#define TMOTOR_R_SENSE_OHM 0.12f
#endif

#endif
