#include "uart_parser.h"

#define FRAME_MAX 32U
#define FRAME_MIN 6U

static uint8_t frame[FRAME_MAX];
static uint8_t frame_len;
static uint8_t frame_pos;

void uart_parser_reset(void)
{
    frame_pos = 0U;
    frame_len = 0U;
}

int uart_parser_busy(void)
{
    return frame_pos != 0U;
}

static int decode_frame(uart_param_t *param)
{
    uint8_t sum = 0U;
    uint8_t i;
    uint8_t pid;

    for (i = 0U; i < frame_len - 1U; i++) {
        sum = (uint8_t)(sum + frame[i]);
    }
    if (sum != frame[frame_len - 1U] || frame[2] != 0x00U) {
        return 0;
    }

    pid = frame[3];
    if (frame_len != ((pid == 0U) ? 7U : 6U)) {
        return 0;
    }

    param->pid = pid;
    param->value = (pid == 0U)
                       ? (uint16_t)(((uint16_t)frame[4] << 8) | frame[5])
                       : frame[4];
    return 1;
}

int uart_parser_feed(uint8_t byte, uart_param_t *param)
{
    int valid = 0;

    if (frame_pos == 0U) {
        if (byte == 0xAAU) {
            frame[0] = byte;
            frame_pos = 1U;
        }
        return 0;
    }

    if (frame_pos == 1U) {
        if (byte < FRAME_MIN || byte > FRAME_MAX) {
            uart_parser_reset();
            if (byte == 0xAAU) {
                frame[0] = byte;
                frame_pos = 1U;
            }
            return 0;
        }
        frame_len = byte;
    }

    frame[frame_pos++] = byte;
    if (frame_pos == frame_len) {
        valid = decode_frame(param);
        uart_parser_reset();
    }
    return valid;
}
