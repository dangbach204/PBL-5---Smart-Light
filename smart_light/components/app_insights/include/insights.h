#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

// poll runs in the application loop, outside the application state mutex.
void insights_poll(bool clock_selected);
// Main loop only: supply a snapshot taken under the application state mutex.
void insights_state(int mode, int effect, bool power, int brightness);
void insights_wifi_disconnected(unsigned reason);
void insights_mqtt_connected(bool connected);
// Call under the controller's existing state mutex, after a state change.
void insights_selection(int mode, int effect, int character);
void insights_error(const char *source, const char *message);
void insights_warning(const char *message, int value);
// Allocation hook: records counters only; never allocates or calls diagnostics.
void insights_alloc_failed(size_t size);

#define INSIGHTS_CHECK(expr) do { \
  esp_err_t insight_err_ = (expr); \
  if (insight_err_ != ESP_OK) insights_error(#expr, esp_err_to_name(insight_err_)); \
  ESP_ERROR_CHECK(insight_err_); \
} while (0)
