#ifndef UART_PARSER_H_
#define UART_PARSER_H_

#include <stdint.h>

typedef struct {
    uint8_t pid;
    uint16_t value;
} uart_param_t;

int uart_parser_feed(uint8_t byte, uart_param_t *param);
int uart_parser_busy(void);
void uart_parser_reset(void);

#endif
