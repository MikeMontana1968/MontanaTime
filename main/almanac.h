/*
 * MontanaTime almanac: sun and moon above-horizon spans, moon phase.
 * Portable C (no ESP-IDF dependencies) so it can be unit-tested on a PC.
 */
#pragma once

#include <stdbool.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One stretch of time during which a body is above the horizon. */
typedef struct {
    time_t start;
    time_t end;
    bool start_is_rise; /* true: a real rise.  false: already up when the window opened */
    bool end_is_set;    /* true: a real set.   false: still up when the window closed   */
} alm_span_t;

#define ALM_WINDOW_S (24 * 3600)

/*
 * Find every span in [from, from + 24 h] where the body is up.
 * lat: degrees north, lon: degrees east (west is negative).
 * Returns the number of spans written (0 = never up, e.g. polar night).
 * A body that is up for the whole window gives one span with both flags false.
 */
int alm_sun_spans(time_t from, double lat, double lon, alm_span_t *out, int max);
int alm_moon_spans(time_t from, double lat, double lon, alm_span_t *out, int max);

/* Altitude above the geometric horizon, degrees (no refraction applied). */
double alm_sun_altitude(time_t t, double lat, double lon);
double alm_moon_altitude(time_t t, double lat, double lon);

/* Sun altitude sampled every step_s seconds starting at from: out[0..count-1], degrees. */
void alm_sun_altitudes(time_t from, int step_s, int count, double lat, double lon, float *out);

/*
 * Illuminated fraction of the moon, 0..1.
 * phase_deg (optional): 0 = new, 90 = first quarter, 180 = full, 270 = last quarter.
 */
double alm_moon_illumination(time_t t, double *phase_deg);

#ifdef __cplusplus
}
#endif
