#include "packet_trace.h"
#include <string.h>
#include <inttypes.h>
#include "cbor.h"
#include "esp_log.h"

static int array_count(const CborValue *map, const char *key) {
  CborValue array, item;
  if (!cbor_value_is_map(map) || cbor_value_map_find_value(map, key, &array) != CborNoError)
    return -1;
  if (!cbor_value_is_valid(&array)) return 0;
  if (!cbor_value_is_array(&array) || cbor_value_enter_container(&array, &item) != CborNoError)
    return -1;
  int count = 0;
  while (!cbor_value_at_end(&item)) {
    if (cbor_value_advance(&item) != CborNoError) return -1;
    ++count;
  }
  return count;
}

// Print wire-level identity and argument shape without dumping the full payload.
static void trace_first_event(const CborValue *diag, const CborValue *traces) {
  CborValue sha, array, first, ts, ro, args;
  char sha_text[17] = "missing";
  size_t sha_size = sizeof(sha_text);
  if (cbor_value_map_find_value(diag, "sha256", &sha) == CborNoError && cbor_value_is_text_string(&sha)) {
    if (cbor_value_copy_text_string(&sha, sha_text, &sha_size, NULL) != CborNoError)
      strcpy(sha_text, "invalid");
  }
  if (cbor_value_map_find_value(traces, "events", &array) != CborNoError ||
      !cbor_value_is_array(&array) || cbor_value_enter_container(&array, &first) != CborNoError ||
      cbor_value_at_end(&first) || !cbor_value_is_map(&first)) return;
  uint64_t timestamp = 0, address = 0;
  if (cbor_value_map_find_value(&first, "ts", &ts) != CborNoError ||
      !cbor_value_is_unsigned_integer(&ts) || cbor_value_get_uint64(&ts, &timestamp) != CborNoError ||
      cbor_value_map_find_value(&first, "ro", &ro) != CborNoError ||
      !cbor_value_is_unsigned_integer(&ro) || cbor_value_get_uint64(&ro, &address) != CborNoError ||
      cbor_value_map_find_value(&first, "av", &args) != CborNoError) {
    ESP_LOGW("app_insights", "First event has incomplete ts/ro/av fields");
    return;
  }
  const char *shape = cbor_value_is_array(&args) ? "array/TLV" :
                      cbor_value_is_text_string(&args) ? "text/STRING" : "invalid";
  ESP_LOGW("app_insights", "First event: sha=%s ts=%" PRIu64 " ro=0x%" PRIx64 " args=%s",
           sha_text, timestamp, address, shape);
}

static void trace_light_variables(const CborValue *data) {
  CborValue array, item;
  if (cbor_value_map_find_value(data, "params", &array) != CborNoError ||
      !cbor_value_is_array(&array) || cbor_value_enter_container(&array, &item) != CborNoError) return;
  while (!cbor_value_at_end(&item)) {
    CborValue key, value;
    char name[16];
    size_t size = sizeof(name);
    if (cbor_value_is_map(&item) &&
        cbor_value_map_find_value(&item, "n", &key) == CborNoError && cbor_value_is_text_string(&key) &&
        cbor_value_copy_text_string(&key, name, &size, NULL) == CborNoError &&
        strncmp(name, "light_", 6) == 0 &&
        cbor_value_map_find_value(&item, "v", &value) == CborNoError && cbor_value_is_integer(&value)) {
      int64_t number;
      if (cbor_value_get_int64(&value, &number) == CborNoError)
        ESP_LOGW("app_insights", "Variable in payload: %s=%" PRId64, name, number);
    }
    if (cbor_value_advance(&item) != CborNoError) break;
  }
}

void insights_trace_packet(const uint8_t *packet, size_t length, int message_id) {
  if (!packet || length < 4) return;
  uint16_t cbor_length;
  memcpy(&cbor_length, packet + 1, sizeof(cbor_length));
  if ((size_t)cbor_length != length - 3) {
    ESP_LOGW("app_insights", "Packet length mismatch: id=%d", message_id);
    return;
  }
  CborParser parser;
  CborValue root, diag, data, traces;
  if (cbor_parser_init(packet + 3, cbor_length, 0, &parser, &root) != CborNoError ||
      !cbor_value_is_map(&root) ||
      cbor_value_map_find_value(&root, "diag", &diag) != CborNoError ||
      !cbor_value_is_map(&diag) ||
      cbor_value_map_find_value(&diag, "data", &data) != CborNoError ||
      !cbor_value_is_map(&data)) {
    ESP_LOGW("app_insights", "MQTT queued: id=%d type=%u bytes=%u (metadata or non-data packet)",
             message_id, packet[0], (unsigned)length);
    return;
  }
  trace_light_variables(&data);
  int events = 0, errors = 0, warnings = 0;
  if (cbor_value_map_find_value(&data, "traces", &traces) == CborNoError && cbor_value_is_map(&traces)) {
    events = array_count(&traces, "events");
    errors = array_count(&traces, "errors");
    warnings = array_count(&traces, "warnings");
    if (events > 0) trace_first_event(&diag, &traces);
  }
  ESP_LOGW("app_insights", "MQTT queued: id=%d type=%u bytes=%u events=%d errors=%d warnings=%d metric_points=%d variable_points=%d",
           message_id, packet[0], (unsigned)length, events, errors, warnings, array_count(&data, "metrics"), array_count(&data, "params"));
}
