#include "mbed.h"
#include "mbed_logger.h"

//#if MBED_LOGGING_ON

Serial mbed_logger_serial(SERIAL_TX, SERIAL_RX);

void mbed_logger(const char* format, ...){
  va_list arg;
  va_start (arg, format);
  mbed_logger_serial.vprintf(format, arg);
  va_end (arg);
}

//#endif