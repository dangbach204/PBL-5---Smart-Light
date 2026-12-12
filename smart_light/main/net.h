#pragma once
void net_init(void);                 // dang ky su kien WiFi/provisioning (goi sau app_network_init)
const char *net_prepare_pin(void);   // tra ma PIN co dinh dung lam PoP khi ghep BLE
void net_poll(void);                 // goi deu dan trong vong lap chinh
