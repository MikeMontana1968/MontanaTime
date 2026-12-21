/*
 * Hourly forecast from Open-Meteo (https://open-meteo.com): free, no API key.
 * The request sends only the configured latitude and longitude.
 */
#include <stdio.h>
#include <stdlib.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

#include "app.h"

static const char *TAG = "weather";

#define BODY_MAX 8192

static cJSON *hourly_array(cJSON *hourly, const char *name, int *len)
{
    cJSON *a = cJSON_GetObjectItem(hourly, name);
    if (!cJSON_IsArray(a)) {
        return NULL;
    }
    int n = cJSON_GetArraySize(a);
    if (n < *len) {
        *len = n;
    }
    return a;
}

int weather_fetch(mt_wx_hour_t *out, int max)
{
    char url[320];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&hourly=temperature_2m,weather_code,is_day"
             "&temperature_unit=%s&timeformat=unixtime&timezone=GMT&forecast_hours=%d",
             g_set.lat, g_set.lon, g_set.fahrenheit ? "fahrenheit" : "celsius", max);

    char *body = malloc(BODY_MAX);
    if (!body) {
        return -1;
    }

    int count = -1;
    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    cJSON *root = NULL;

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Connect failed: %s", esp_err_to_name(err));
        goto done;
    }
    esp_http_client_fetch_headers(client);
    int len = esp_http_client_read_response(client, body, BODY_MAX - 1);
    int status = esp_http_client_get_status_code(client);
    if (status != 200 || len <= 0) {
        ESP_LOGW(TAG, "HTTP status %d, %d bytes", status, len);
        goto done;
    }
    body[len] = '\0';

    root = cJSON_Parse(body);
    cJSON *hourly = cJSON_GetObjectItem(root, "hourly");
    int n = max;
    cJSON *times = hourly ? hourly_array(hourly, "time", &n) : NULL;
    cJSON *temps = hourly ? hourly_array(hourly, "temperature_2m", &n) : NULL;
    cJSON *codes = hourly ? hourly_array(hourly, "weather_code", &n) : NULL;
    cJSON *days = hourly ? hourly_array(hourly, "is_day", &n) : NULL;
    if (!times || !temps || !codes || !days || n <= 0) {
        ESP_LOGW(TAG, "Unexpected response (truncated or changed format)");
        goto done;
    }
    for (int i = 0; i < n; i++) {
        out[i].t = (time_t)cJSON_GetArrayItem(times, i)->valuedouble;
        out[i].temp = (float)cJSON_GetArrayItem(temps, i)->valuedouble;
        out[i].code = (uint8_t)cJSON_GetArrayItem(codes, i)->valueint;
        out[i].is_day = cJSON_GetArrayItem(days, i)->valueint != 0;
    }
    count = n;
    ESP_LOGI(TAG, "Got %d hourly forecasts, now %.0f deg, code %d", n, out[0].temp, out[0].code);

done:
    cJSON_Delete(root);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    free(body);
    return count;
}
