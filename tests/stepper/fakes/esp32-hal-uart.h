#pragma once
#include "sdk.h"
inline int8_t uart_get_RxPin(uint8_t) { return fake::state.console_rx; }
inline int8_t uart_get_TxPin(uint8_t) { return fake::state.console_tx; }
