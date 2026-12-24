// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "esp_err.h"
// The test defines these functions and plays one scripted answer per request.
typedef struct TestHttpClient *esp_http_client_handle_t;
enum esp_http_client_event_id_t { HTTP_EVENT_ON_CONNECTED, HTTP_EVENT_ON_HEADER, HTTP_EVENT_ON_DATA };
enum esp_http_client_method_t { HTTP_METHOD_GET, HTTP_METHOD_POST };
struct esp_http_client_event_t {
    esp_http_client_event_id_t event_id;
    void *data;
    int data_len;
    void *user_data;
    char *header_key, *header_value;
};
struct esp_http_client_config_t {
    const char *url, *cert_pem;
    esp_http_client_method_t method;
    esp_err_t (*crt_bundle_attach)(void *);
    bool skip_cert_common_name_check, disable_auto_redirect;
    int timeout_ms;
    esp_err_t (*event_handler)(esp_http_client_event_t *);
    void *user_data;
};
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t, const char *, const char *);
esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t, const char *, int);
esp_err_t esp_http_client_perform(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
int esp_http_client_get_errno(esp_http_client_handle_t);
esp_err_t esp_http_client_get_and_clear_last_tls_error(esp_http_client_handle_t, int *, int *);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t);
