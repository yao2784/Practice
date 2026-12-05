#include "uart_parser.h"

uint8_t uart_checksum(const uint8_t *bytes, uint8_t count)
{
    uint8_t sum = 0U;
    for (uint8_t i = 0U; i < count; ++i) {
        sum = (uint8_t)(sum + bytes[i]);
    }
    return sum;
}

static uint16_t get_u16(const uint8_t *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
}

void uart_put_u16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value >> 8);
    bytes[1] = (uint8_t)value;
}

bool uart_parser_feed(uart_parser_t *parser, uint8_t byte, bool reset_before)
{
    if (reset_before ||
        (parser->position == 1U && (byte < UART_FRAME_MIN || byte > UART_FRAME_MAX))) {
        parser->position = 0U;
    }

    /* 只有等待帧头时才识别 AA，长度非法的 AA 也能成为下一帧的帧头。 */
    if (parser->position == 0U && byte != UART_FRAME_HEAD) {
        return false;
    }
    parser->frame[parser->position++] = byte;
    if (parser->position > 1U && parser->position == parser->frame[1]) {
        uint8_t checksum_index = (uint8_t)(parser->position - 1U);
        parser->position = 0U;
        return uart_checksum(parser->frame, checksum_index) == parser->frame[checksum_index];
    }
    return false;
}

uart_decode_t uart_decode_request(const uint8_t *frame, uart_request_t *request,
                                  uart_result_t *error)
{
    uint8_t length = frame[1];
    request->command = frame[2];
    request->seq = 0U;

    switch (request->command) {
    case UART_CMD_WRITE_ACK:
    case UART_CMD_STATUS:
    case UART_CMD_ERROR:
        return UART_DECODE_IGNORE;

    case UART_CMD_READ:
    case UART_CMD_WRITE:
        /* 旧写帧的偏移 3–4 不含序号。 */
        if (request->command != UART_CMD_WRITE || length > 7U) {
            request->seq = get_u16(&frame[3]);
        }
        if (length != (request->command == UART_CMD_READ ? 6U : 9U)) {
            *error = UART_RESULT_LENGTH;
            return UART_DECODE_ERROR;
        }
        if (request->seq == 0U) {
            *error = UART_RESULT_SEQ;
            return UART_DECODE_ERROR;
        }
        if (request->command == UART_CMD_WRITE) {
            request->pid = frame[5];
            request->value = get_u16(&frame[6]);
        }
        return UART_DECODE_REQUEST;

    default:
        *error = UART_RESULT_COMMAND;
        return UART_DECODE_ERROR;
    }
}
