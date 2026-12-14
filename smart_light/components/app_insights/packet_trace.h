#pragma once
#include <stddef.h>
#include <stdint.h>
void insights_trace_packet(const uint8_t *packet, size_t length, int message_id);
