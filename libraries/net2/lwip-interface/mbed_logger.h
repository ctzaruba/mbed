#ifndef LOGGER_BORYS
#define LOGGER_BORYS

#ifdef __cplusplus
extern "C" {
#endif

#ifndef MBED_LOGGING_ON
#define MBED_LOGGING_ON
#endif

//#if MBED_LOGGING_ON
void mbed_logger(const char* format, ...);
//#endif

#ifdef __cplusplus
}
#endif

#endif
