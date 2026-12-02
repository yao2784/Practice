#include "app.h"
#include "main.h"
#include "tach.h"

#include <stdio.h>

#define TACH_SAMPLE_MS 100U
#define TACH_WINDOW_MS 2000U
#define TACH_HISTORY_SIZE (TACH_WINDOW_MS / TACH_SAMPLE_MS + 1U)
#define TACH_PRINT_MS 500U
#define TACH_UART_WAIT_MS 5U
#if TACH_EDGE_DIAG_ENABLE
#define TACH_TICKS_PER_MS (TACH_TIMER_HZ / 1000U)
#define TACH_US_PER_TICK (1000000U / TACH_TIMER_HZ)
#define TACH_MAX_EDGE_SPAN_MS 650U
#endif

typedef struct {
    uint32_t time_ms;
    uint32_t pulse_count;
} tach_point_t;

/* One writer and one aligned halfword read on Cortex-M3. */
static volatile uint16_t s_fan_rpm;

uint16_t app_get_fan_rpm(void)
{
    return s_fan_rpm;
}

static void update_fan_rpm(const tach_sample_t *sample)
{
    static tach_point_t history[TACH_HISTORY_SIZE];
    static uint32_t oldest;
    static uint32_t used;
    uint32_t new_pulses = 0U;

    if (used != 0U) {
        const tach_point_t *last = &history[(oldest + used - 1U) % TACH_HISTORY_SIZE];
        uint32_t elapsed = sample->time_ms - last->time_ms;
        if (elapsed >= TACH_TIMEOUT_MS) {
            used = 0U;
            s_fan_rpm = 0U;
        } else {
            new_pulses = sample->pulse_count - last->pulse_count;
        }
    }
    if (!sample->pulse_fresh) {
        used = 0U;
        s_fan_rpm = 0U;
        return;
    }

    while (used != 0U && (used == TACH_HISTORY_SIZE ||
           sample->time_ms - history[oldest].time_ms > TACH_WINDOW_MS)) {
        oldest = (oldest + 1U) % TACH_HISTORY_SIZE;
        --used;
    }
    if (used != 0U && new_pulses != 0U) {
        uint32_t elapsed = sample->time_ms - history[oldest].time_ms;
        if (elapsed != 0U) {
            uint32_t pulses = sample->pulse_count - history[oldest].pulse_count;
            uint32_t divisor = TACH_PPR * elapsed;
            uint64_t rpm = (60000ULL * pulses + divisor / 2U) / divisor;
            s_fan_rpm = (uint16_t)(rpm > UINT16_MAX ? UINT16_MAX : rpm);
        }
    }
    history[(oldest + used) % TACH_HISTORY_SIZE] =
        (tach_point_t){sample->time_ms, sample->pulse_count};
    ++used;
}

static bool send_frame(uart_tx_frame_t *frame, int length)
{
    if (length <= 0 || (size_t)length >= sizeof(frame->data)) {
        Error_Handler();
    }
    frame->len = (uint16_t)length;
    osStatus_t result = osMessageQueuePut(UartQueueHandle, frame, 0U, TACH_UART_WAIT_MS);
    if (result != osOK && result != osErrorTimeout && result != osErrorResource) {
        Error_Handler();
    }
    return result == osOK;
}

static void print_sample(uint32_t now, const tach_sample_t *sample)
{
#if TACH_EDGE_DIAG_ENABLE
    tach_edge_t edges[TACH_EDGE_CAPACITY];
    static tach_edge_t previous;
    static bool have_previous;
#endif
    uart_tx_frame_t frame = {0};
    uint32_t frequency = sample->ticks == 0U ? 0U : TACH_TIMER_HZ / sample->ticks;
    int length = snprintf((char *)frame.data, sizeof(frame.data),
                          "t=%lums f=%luHz T=%u rpm=%u n=%lu\r\n",
                          (unsigned long)now, (unsigned long)frequency,
                          (unsigned int)sample->ticks, (unsigned int)sample->rpm,
                          (unsigned long)sample->pulse_count);
    (void)send_frame(&frame, length);

#if TACH_EDGE_DIAG_ENABLE
    uint32_t dropped;
    uint32_t count = TACH_ReadEdges(edges, &dropped);
    for (uint32_t index = 0U; index < count; ++index) {
        tach_edge_t edge = edges[index];
        uint32_t elapsed_ms = edge.time_ms - previous.time_ms;
        uint16_t ticks = (uint16_t)(edge.counter - previous.counter);
        long duration_us = -1L;

        /* Use the millisecond clock to reject ambiguous or out-of-order captures. */
        if (have_previous && previous.overcapture == 0U && edge.overcapture == 0U &&
            edge.rising != previous.rising && elapsed_ms < TACH_MAX_EDGE_SPAN_MS &&
            ticks / TACH_TICKS_PER_MS <= elapsed_ms + 2U &&
            elapsed_ms <= ticks / TACH_TICKS_PER_MS + 2U) {
            duration_us = (long)ticks * TACH_US_PER_TICK;
        }
        length = snprintf((char *)frame.data, sizeof(frame.data),
                          "edge=%c t=%lums c=%u d=%ldus ov=%u\r\n",
                          edge.rising != 0U ? 'R' : 'F', (unsigned long)edge.time_ms,
                          (unsigned int)edge.counter, duration_us,
                          (unsigned int)edge.overcapture);
        have_previous = send_frame(&frame, length);
        previous = edge;
    }
    if (dropped != 0U) {
        length = snprintf((char *)frame.data, sizeof(frame.data),
                          "edge_drop=%lu\r\n", (unsigned long)dropped);
        (void)send_frame(&frame, length);
        have_previous = false;
    }
#endif
}

void StartTachTask(void *argument)
{
    (void)argument;
    TACH_Start();
    uint32_t next_sample = osKernelGetTickCount();
    uint32_t next_print = next_sample;

    for (;;) {
        uint32_t now = osKernelGetTickCount();
        tach_sample_t sample = TACH_GetSample();
        update_fan_rpm(&sample);

        uint32_t print_lateness = now - next_print;
        if (print_lateness < UINT32_MAX / 2U) {
            print_sample(now, &sample);
            next_print = now + TACH_PRINT_MS - print_lateness % TACH_PRINT_MS;
        }

        next_sample += TACH_SAMPLE_MS;
        if (osDelayUntil(next_sample) == osErrorParameter) {
            /* Rebase after a missed deadline instead of taking catch-up samples. */
            next_sample = osKernelGetTickCount();
        }
    }
}
