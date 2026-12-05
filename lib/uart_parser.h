#ifndef UART_PARSER_H_
#define UART_PARSER_H_

#include <stdbool.h>
#include <stdint.h>

#define UART_FRAME_HEAD 0xAAU
#define UART_FRAME_MIN  6U
#define UART_FRAME_MAX  32U
#define UART_GAP_MS     300U

typedef enum {
    UART_CMD_WRITE = 0x00,
    UART_CMD_WRITE_ACK = 0x01,
    UART_CMD_READ = 0x02,
    UART_CMD_STATUS = 0x03,
    UART_CMD_ERROR = 0x04
} uart_command_t;

typedef enum {
    UART_RESULT_OK = 0x00,
    UART_RESULT_COMMAND = 0x01,
    UART_RESULT_LENGTH = 0x02,
    UART_RESULT_PID = 0x03,
    UART_RESULT_RANGE = 0x04,
    UART_RESULT_STEP = 0x05,
    UART_RESULT_BUSY = 0x06,
    UART_RESULT_INTERNAL = 0x07,
    UART_RESULT_SEQ = 0x08
} uart_result_t;

typedef enum {
    UART_PID_START_TEMP,
    UART_PID_HUMIDITY_LIMIT,
    UART_PID_MODE,
    UART_PID_MANUAL_PWM
} uart_pid_t;

typedef struct {
    uint8_t frame[UART_FRAME_MAX];
    uint8_t position;
} uart_parser_t;

typedef struct {
    uint16_t seq;
    uint16_t value;
    uint8_t command;
    uint8_t pid;
    uint8_t port;
} uart_request_t;

typedef enum {
    UART_DECODE_IGNORE,
    UART_DECODE_REQUEST,
    UART_DECODE_ERROR
} uart_decode_t;

bool uart_parser_feed(uart_parser_t *parser, uint8_t byte, bool reset_before);
uart_decode_t uart_decode_request(const uint8_t *frame, uart_request_t *request,
                                  uart_result_t *error);
uint8_t uart_checksum(const uint8_t *bytes, uint8_t count);
void uart_put_u16(uint8_t *bytes, uint16_t value);

#endif
