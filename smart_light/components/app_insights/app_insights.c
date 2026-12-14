/*
   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include "app_insights.h"
#include "state_variables.h"
#include "packet_trace.h"

#include <esp_err.h>
#include <esp_log.h>
#define TAG "app_insights"
#ifdef CONFIG_ESP_INSIGHTS_ENABLED
#include <esp_rmaker_mqtt.h>
#include <esp_insights.h>
#include <string.h>
#include <esp_rmaker_core.h>
#include <esp_rmaker_common_events.h>
#include <freertos/FreeRTOS.h>

/* Track only Insights publishes: RainMaker also uses this MQTT connection. */
static portMUX_TYPE s_pending_lock = portMUX_INITIALIZER_UNLOCKED;
static int s_pending_ids[8];
static uint8_t s_pending_types[8];
static unsigned s_pending_next;

static void track_publish(int msg_id, uint8_t type)
{
    portENTER_CRITICAL(&s_pending_lock);
    unsigned slot = s_pending_next++ % 8;
    s_pending_ids[slot] = msg_id;
    s_pending_types[slot] = type;
    portEXIT_CRITICAL(&s_pending_lock);
}

static bool finish_publish(int msg_id, uint8_t *type)
{
    bool found = false;
    if (msg_id <= 0) return false;
    portENTER_CRITICAL(&s_pending_lock);
    for (unsigned i = 0; i < 8; ++i) {
        if (s_pending_ids[i] == msg_id) {
            if (type) *type = s_pending_types[i];
            s_pending_ids[i] = 0;
            found = true;
            break;
        }
    }
    portEXIT_CRITICAL(&s_pending_lock);
    return found;
}

/* SmartLight explicitly records events plus Wi-Fi warnings/errors in insights.c.
 * Keep all three types enabled regardless of the console verbosity. */
#define APP_INSIGHTS_LOG_TYPE (ESP_DIAG_LOG_TYPE_ERROR | ESP_DIAG_LOG_TYPE_WARNING | ESP_DIAG_LOG_TYPE_EVENT)

#define INSIGHTS_TOPIC_SUFFIX       "diagnostics/from-node"
#define INSIGHTS_TOPIC_RULE         "insights_message_delivery"

static int app_insights_data_send(void *data, size_t len)
{
    char topic[128];
    int msg_id = -1;
    if (data == NULL || len == 0) {
        return -1;
    }
    char *node_id = esp_rmaker_get_node_id();
    if (!node_id) {
        ESP_LOGE(TAG, "Insights publish failed: node ID unavailable");
        return -1;
    }
    if (esp_rmaker_mqtt_is_budget_available() == false) {
        /* Let the Insights periodic sender retry when the shared budget revives. */
        ESP_LOGW(TAG, "Insights MQTT budget unavailable (type %u)", ((uint8_t *)data)[0]);
        return ESP_FAIL;
    }
    esp_rmaker_create_mqtt_topic(topic, sizeof(topic), INSIGHTS_TOPIC_SUFFIX, INSIGHTS_TOPIC_RULE);
    esp_err_t err = esp_rmaker_mqtt_publish(topic, data, len, RMAKER_MQTT_QOS1, &msg_id);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Insights MQTT publish failed (type %u): %s", ((uint8_t *)data)[0], esp_err_to_name(err));
        return -1;
    } else if (msg_id <= 0) {
        ESP_LOGE(TAG, "Insights MQTT publish returned no message ID (type %u)", ((uint8_t *)data)[0]);
        return -1;
    }
    track_publish(msg_id, ((uint8_t *)data)[0]);
    insights_trace_packet(data, len, msg_id);

    return msg_id;
}

static void rmaker_common_event_handler(void* arg, esp_event_base_t event_base,
                                        int32_t event_id, void* event_data)
{
    if (event_base != RMAKER_COMMON_EVENT) {
        return;
    }
    esp_insights_transport_event_data_t data;
    uint8_t packet_type = 0;
    switch(event_id) {
        case RMAKER_MQTT_EVENT_PUBLISHED:
            if (!event_data) break;
            memset(&data, 0, sizeof(data));
            data.msg_id = *(int *)event_data;
            if (!finish_publish(data.msg_id, &packet_type)) break;
            ESP_LOGW(TAG, "MQTT broker ACK: id=%d", data.msg_id);
            if (packet_type == 3) insights_variables_refresh(); // metadata ACK
            esp_err_t ack_err = esp_event_post(INSIGHTS_EVENT, INSIGHTS_EVENT_TRANSPORT_SEND_SUCCESS, &data, sizeof(data), 0);
            if (ack_err != ESP_OK) ESP_LOGE(TAG, "Cannot forward ACK: %s", esp_err_to_name(ack_err));
            break;
#ifdef CONFIG_MQTT_REPORT_DELETED_MESSAGES
        case RMAKER_MQTT_EVENT_MSG_DELETED:
            if (!event_data) break;
            memset(&data, 0, sizeof(data));
            data.msg_id = *(int *)event_data;
            if (!finish_publish(data.msg_id, NULL)) break;
            esp_event_post(INSIGHTS_EVENT, INSIGHTS_EVENT_TRANSPORT_SEND_FAILED, &data, sizeof(data), 0);
            break;
#endif /* CONFIG_MQTT_REPORT_DELETED_MESSAGES */
        default:
            break;
    }
}
#endif /* CONFIG_ESP_INSIGHTS_ENABLED */

#if CONFIG_ESP_INSIGHTS_ENABLED
static bool s_transport_registered;
static bool s_enabled;
#endif

esp_err_t app_insights_enable(void)
{
#ifdef CONFIG_ESP_INSIGHTS_ENABLED
    if (s_enabled) return ESP_OK;
#ifndef CONFIG_ESP_INSIGHTS_TRANSPORT_MQTT
    ESP_LOGE(TAG, "SmartLight Insights requires the RainMaker MQTT transport");
    return ESP_ERR_NOT_SUPPORTED;
#endif
    /* Initialize the event loop, if not done already. */
    esp_err_t err = esp_event_loop_create_default();
    /* If the default event loop is already initialized, we get ESP_ERR_INVALID_STATE */
    if (err != ESP_OK) {
        if (err == ESP_ERR_INVALID_STATE) {
            ESP_LOGI(TAG, "Event loop already exists");
        } else {
            ESP_LOGE(TAG, "Failed to create default event loop, err = %x", err);
            return err;
        }
    }
#ifdef CONFIG_ESP_RMAKER_SELF_CLAIM
    ESP_LOGW(TAG, "Nodes with Self Claiming may not be accessible for Insights.");
#endif
    char *node_id = esp_rmaker_get_node_id();
    if (!node_id || !node_id[0]) {
        ESP_LOGE(TAG, "Cannot enable Insights before RainMaker has a node ID");
        return ESP_ERR_INVALID_STATE;
    }

    if (!s_transport_registered) {
        esp_insights_transport_config_t transport = {
            .callbacks.data_send = app_insights_data_send,
        };
        err = esp_insights_transport_register(&transport);
        if (err != ESP_OK) return err;
        err = esp_event_handler_register(RMAKER_COMMON_EVENT, ESP_EVENT_ANY_ID,
                                         rmaker_common_event_handler, NULL);
        if (err != ESP_OK) {
            esp_insights_transport_unregister();
            return err;
        }
        s_transport_registered = true;
    }

    esp_insights_config_t config = {
        .log_type = APP_INSIGHTS_LOG_TYPE,
        .node_id  = node_id,
        /* ESP32-C3 has no PSRAM. */
        .alloc_ext_ram = false,
    };

    err = esp_insights_enable(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable ESP Insights: %s", esp_err_to_name(err));
        return err;
    }

    s_enabled = true;
    ESP_LOGI(TAG, "SmartLight Insights enabled for node %s (errors/warnings/events)", node_id);

#ifdef CONFIG_ESP_INSIGHTS_CMD_RESP_ENABLED
    if (esp_insights_cmd_resp_enable() != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable insights command response");
    }
#endif
#else
    ESP_LOGW(TAG, "Enable CONFIG_ESP_INSIGHTS_ENABLED to get Insights.");
    return ESP_ERR_NOT_SUPPORTED;
#endif /* ! CONFIG_ESP_INSIGHTS_ENABLED */
    return ESP_OK;
}
