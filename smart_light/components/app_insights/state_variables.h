#pragma once
#include "esp_err.h"
esp_err_t insights_variables_register(void);
void insights_variables_report(void);

// Thread-safe request; the next main-loop report resends the complete snapshot.
void insights_variables_refresh(void);
