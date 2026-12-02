#ifndef TACH_H_
#define TACH_H_

#include <stdbool.h>
#include <stdint.h>

#define TACH_PPR          4U     /* Verify with a manual pulse count. */
#define TACH_TIMEOUT_MS   500U
#define TACH_TIMER_HZ     100000U
#ifndef TACH_EDGE_DIAG_ENABLE
#define TACH_EDGE_DIAG_ENABLE 1
#endif

typedef struct {
    uint16_t ticks;
    uint16_t rpm;
    uint32_t pulse_count;
    uint32_t time_ms;
    bool pulse_fresh;
} tach_sample_t;

void TACH_Start(void);
bool TACH_CaptureIRQ(void);

#if TACH_EDGE_DIAG_ENABLE
#define TACH_EDGE_CAPACITY 16U

typedef struct {
    uint32_t time_ms;
    uint16_t counter;
    uint8_t rising;
    uint8_t overcapture;
} tach_edge_t;

uint32_t TACH_ReadEdges(tach_edge_t edges[TACH_EDGE_CAPACITY], uint32_t *dropped);
#endif

/* Read a coherent sample. Ticks and RPM are zero without a fresh period. */
tach_sample_t TACH_GetSample(void);
uint16_t TACH_GetRpm(void);
uint16_t TACH_GetTicks(void);
uint32_t TACH_GetPulseCount(void);

#endif
