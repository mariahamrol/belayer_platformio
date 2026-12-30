// Funkcje systemowe, których SDK Edge Impulse wymaga poza ESP32
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include "edge-impulse-sdk/porting/ei_classifier_porting.h"
EI_IMPULSE_ERROR ei_run_impulse_check_canceled() { return EI_IMPULSE_OK; }
EI_IMPULSE_ERROR ei_sleep(int32_t) { return EI_IMPULSE_OK; }
uint64_t ei_read_timer_ms() { return 0; }
uint64_t ei_read_timer_us() { return 0; }
void ei_printf(const char* f, ...) { va_list a; va_start(a, f); vfprintf(stderr, f, a); va_end(a); }
void ei_printf_float(float f) { fprintf(stderr, "%f", f); }
void* ei_malloc(size_t s) { return malloc(s); }
void* ei_calloc(size_t n, size_t s) { return calloc(n, s); }
void ei_free(void* p) { free(p); }
extern "C" void DebugLog(const char* s) { fprintf(stderr, "%s", s); }
