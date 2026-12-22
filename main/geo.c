/*
 * MontanaTime: US zip code -> latitude, longitude, time zone and place name,
 * using Open-Meteo's geocoding service (free, no API key). The request sends
 * only the zip code.
 *
 * The parsing and the time zone table are plain C (plus cJSON) and are tested
 * on a PC (test/setup_test.c); the HTTP call needs the board.
 */
#include <stdio.h>
#include <string.h>

#include "cJSON.h"

#include "app.h"

/* The US time zone names Open-Meteo can return, and the rule the C library needs for each. */
#define DST ",M3.2.0,M11.1.0" /* second Sunday of March to first Sunday of November */

static const struct {
    const char *name; /* compared as a prefix, so "America/Indiana/" covers every county */
    const char *posix;
} s_zones[] = {
    { "America/Indiana/Tell_City", "CST6CDT" DST },
    { "America/Indiana/Knox", "CST6CDT" DST },
    { "America/Indiana/", "EST5EDT" DST },
    { "America/Kentucky/", "EST5EDT" DST },
    { "America/New_York", "EST5EDT" DST },
    { "America/Detroit", "EST5EDT" DST },
    { "America/North_Dakota/", "CST6CDT" DST },
    { "America/Chicago", "CST6CDT" DST },
    { "America/Menominee", "CST6CDT" DST },
    { "America/Denver", "MST7MDT" DST },
    { "America/Boise", "MST7MDT" DST },
    { "America/Phoenix", "MST7" },
    { "America/Los_Angeles", "PST8PDT" DST },
    { "America/Anchorage", "AKST9AKDT" DST },
    { "America/Juneau", "AKST9AKDT" DST },
    { "America/Sitka", "AKST9AKDT" DST },
    { "America/Metlakatla", "AKST9AKDT" DST },
    { "America/Yakutat", "AKST9AKDT" DST },
    { "America/Nome", "AKST9AKDT" DST },
    { "America/Adak", "HST10HDT" DST },
    { "Pacific/Honolulu", "HST10" },
};

const char *mt_geo_posix_tz(const char *zone_name)
{
    for (size_t i = 0; i < sizeof(s_zones) / sizeof(s_zones[0]); i++) {
        if (strncmp(zone_name, s_zones[i].name, strlen(s_zones[i].name)) == 0) {
            return s_zones[i].posix;
        }
    }
    return NULL;
}

bool mt_geo_zip_ok(const char *zip)
{
    if (strlen(zip) != 5) {
        return false;
    }
    for (int i = 0; i < 5; i++) {
        if (zip[i] < '0' || zip[i] > '9') {
            return false;
        }
    }
    return true;
}

static bool has_postcode(const cJSON *place, const char *zip)
{
    const cJSON *codes = cJSON_GetObjectItem(place, "postcodes"), *c;
    cJSON_ArrayForEach(c, codes) {
        if (cJSON_IsString(c) && strcmp(c->valuestring, zip) == 0) {
            return true;
        }
    }
    return false;
}

int mt_geo_parse(const char *json, const char *zip, mt_geo_t *out)
{
    cJSON *root = cJSON_Parse(json);
    if (!root) {
        return MT_GEO_ERROR;
    }
    int result = MT_GEO_NOT_FOUND;
    const cJSON *places = cJSON_GetObjectItem(root, "results"), *p;
    cJSON_ArrayForEach(p, places) {
        const cJSON *lat = cJSON_GetObjectItem(p, "latitude");
        const cJSON *lon = cJSON_GetObjectItem(p, "longitude");
        const cJSON *zone = cJSON_GetObjectItem(p, "timezone");
        const cJSON *name = cJSON_GetObjectItem(p, "name");
        const cJSON *state = cJSON_GetObjectItem(p, "admin1");
        if (!has_postcode(p, zip) || !cJSON_IsNumber(lat) || !cJSON_IsNumber(lon) || !cJSON_IsString(zone)) {
            continue;
        }
        const char *tz = mt_geo_posix_tz(zone->valuestring);
        if (!tz) {
            result = MT_GEO_NO_ZONE;
            continue;
        }
        out->lat = lat->valuedouble;
        out->lon = lon->valuedouble;
        snprintf(out->tz, sizeof(out->tz), "%s", tz);
        if (cJSON_IsString(name) && cJSON_IsString(state)) {
            snprintf(out->place, sizeof(out->place), "%s, %s", name->valuestring, state->valuestring);
        } else {
            snprintf(out->place, sizeof(out->place), "%s", cJSON_IsString(name) ? name->valuestring : zip);
        }
        result = MT_GEO_OK;
        break;
    }
    cJSON_Delete(root);
    return result;
}

#ifndef MT_HOST_TEST

#include <stdlib.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

static const char *TAG = "geo";

#define BODY_MAX (32 * 1024) /* a big city lists hundreds of zip codes */

int geo_lookup_zip(const char *zip, mt_geo_t *out)
{
    if (!mt_geo_zip_ok(zip)) {
        return MT_GEO_NOT_FOUND;
    }
    char url[160];
    snprintf(url, sizeof(url),
             "https://geocoding-api.open-meteo.com/v1/search?name=%s&countryCode=US&count=5&format=json", zip);

    char *body = malloc(BODY_MAX);
    if (!body) {
        return MT_GEO_ERROR;
    }
    int result = MT_GEO_ERROR;
    esp_http_client_config_t cfg = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 10000,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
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
    result = mt_geo_parse(body, zip, out);
    if (result == MT_GEO_OK) {
        ESP_LOGI(TAG, "%s: %s, %.4f, %.4f, %s", zip, out->place, out->lat, out->lon, out->tz);
    } else {
        ESP_LOGW(TAG, "%s: no usable match (%d)", zip, result);
    }

done:
    esp_http_client_cleanup(client);
    free(body);
    return result;
}

#endif /* MT_HOST_TEST */
