/*
 * Low-precision sun and moon positions (Astronomical Almanac formulas).
 * Sun is good to ~0.01 deg, moon to ~0.3 deg, which puts rise and set
 * times within a minute or two: plenty for a clock dial.
 */
#include "almanac.h"

#include <math.h>

#define DEG (M_PI / 180.0)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Altitude of the body's centre at which its upper limb touches the horizon. */
#define SUN_H0_DEG (-0.833) /* 34' refraction + 16' semi-diameter */

typedef struct {
    double ra;   /* right ascension, radians */
    double dec;  /* declination, radians */
    double lon;  /* ecliptic longitude, degrees */
    double par;  /* horizontal parallax, degrees (moon only) */
} body_t;

static double sind(double d) { return sin(d * DEG); }
static double cosd(double d) { return cos(d * DEG); }

static double norm360(double d)
{
    d = fmod(d, 360.0);
    return d < 0 ? d + 360.0 : d;
}

/* Days since J2000.0 (2000-01-01 12:00 UTC). Unix epoch is JD 2440587.5. */
static double days_j2000(time_t t)
{
    return (double)t / 86400.0 + 2440587.5 - 2451545.0;
}

static void ecl_to_equ(double lon_deg, double lat_deg, double n, body_t *b)
{
    double eps = 23.439 - 0.0000004 * n;
    double l = cosd(lat_deg) * cosd(lon_deg);
    double m = cosd(eps) * cosd(lat_deg) * sind(lon_deg) - sind(eps) * sind(lat_deg);
    double z = sind(eps) * cosd(lat_deg) * sind(lon_deg) + cosd(eps) * sind(lat_deg);
    b->ra = atan2(m, l);
    b->dec = asin(z);
    b->lon = norm360(lon_deg);
}

static void sun_pos(time_t t, body_t *b)
{
    double n = days_j2000(t);
    double L = 280.460 + 0.9856474 * n;
    double g = 357.528 + 0.9856003 * n;
    double lon = L + 1.915 * sind(g) + 0.020 * sind(2 * g);
    ecl_to_equ(lon, 0.0, n, b);
    b->par = 0.0;
}

static void moon_pos(time_t t, body_t *b)
{
    double n = days_j2000(t);
    double T = n / 36525.0;
    double lon = 218.32 + 481267.881 * T
                 + 6.29 * sind(135.0 + 477198.87 * T)
                 - 1.27 * sind(259.3 - 413335.36 * T)
                 + 0.66 * sind(235.7 + 890534.22 * T)
                 + 0.21 * sind(269.9 + 954397.74 * T)
                 - 0.19 * sind(357.5 + 35999.05 * T)
                 - 0.11 * sind(186.5 + 966404.03 * T);
    double lat = 5.13 * sind(93.3 + 483202.02 * T)
                 + 0.28 * sind(228.2 + 960400.89 * T)
                 - 0.28 * sind(318.3 + 6003.15 * T)
                 - 0.17 * sind(217.6 - 407332.21 * T);
    ecl_to_equ(lon, lat, n, b);
    b->par = 0.9508
             + 0.0518 * cosd(135.0 + 477198.87 * T)
             + 0.0095 * cosd(259.3 - 413335.36 * T)
             + 0.0078 * cosd(235.7 + 890534.22 * T)
             + 0.0028 * cosd(269.9 + 954397.74 * T);
}

/* Geocentric altitude in degrees. */
static double altitude(time_t t, const body_t *b, double lat, double lon)
{
    double n = days_j2000(t);
    double gmst = 280.46061837 + 360.98564736629 * n; /* degrees */
    double ha = (gmst + lon) * DEG - b->ra;
    double s = sind(lat) * sin(b->dec) + cosd(lat) * cos(b->dec) * cos(ha);
    return asin(s) / DEG;
}

double alm_sun_altitude(time_t t, double lat, double lon)
{
    body_t b;
    sun_pos(t, &b);
    return altitude(t, &b, lat, lon);
}

void alm_sun_altitudes(time_t from, int step_s, int count, double lat, double lon, float *out)
{
    for (int i = 0; i < count; i++) {
        out[i] = (float)alm_sun_altitude(from + (time_t)i * step_s, lat, lon);
    }
}

double alm_moon_altitude(time_t t, double lat, double lon)
{
    body_t b;
    moon_pos(t, &b);
    return altitude(t, &b, lat, lon);
}

/* Positive while the body counts as "up". */
static double sun_up(time_t t, double lat, double lon)
{
    return alm_sun_altitude(t, lat, lon) - SUN_H0_DEG;
}

static double moon_up(time_t t, double lat, double lon)
{
    body_t b;
    moon_pos(t, &b);
    /* Meeus: h0 = 0.7275 * parallax - 34' (parallax lifts the threshold). */
    return altitude(t, &b, lat, lon) - (0.7275 * b.par - 0.5667);
}

typedef double (*up_fn_t)(time_t, double, double);

/* Bisect a sign change between a and b down to one second. */
static time_t refine(up_fn_t f, time_t a, time_t b, double lat, double lon)
{
    bool a_up = f(a, lat, lon) > 0;
    while (b - a > 1) {
        time_t mid = a + (b - a) / 2;
        if ((f(mid, lat, lon) > 0) == a_up) {
            a = mid;
        } else {
            b = mid;
        }
    }
    return b;
}

static int find_spans(up_fn_t f, time_t from, double lat, double lon, alm_span_t *out, int max)
{
    const int step = 300; /* 5 min: far shorter than any real up or down period */
    int n = 0;
    bool up = f(from, lat, lon) > 0;

    if (up && n < max) {
        out[n] = (alm_span_t){ .start = from, .end = from + ALM_WINDOW_S };
    }
    for (time_t t = from; t < from + ALM_WINDOW_S; t += step) {
        time_t t2 = t + step;
        if (t2 > from + ALM_WINDOW_S) {
            t2 = from + ALM_WINDOW_S;
        }
        bool up2 = f(t2, lat, lon) > 0;
        if (up2 == up) {
            continue;
        }
        time_t x = refine(f, t, t2, lat, lon);
        if (up) { /* set */
            if (n < max) {
                out[n].end = x;
                out[n].end_is_set = true;
                n++;
            }
        } else if (n < max) { /* rise */
            out[n] = (alm_span_t){ .start = x, .end = from + ALM_WINDOW_S, .start_is_rise = true };
        }
        up = up2;
    }
    if (up && n < max) {
        n++; /* still up when the window closes */
    }
    return n;
}

int alm_sun_spans(time_t from, double lat, double lon, alm_span_t *out, int max)
{
    return find_spans(sun_up, from, lat, lon, out, max);
}

int alm_moon_spans(time_t from, double lat, double lon, alm_span_t *out, int max)
{
    return find_spans(moon_up, from, lat, lon, out, max);
}

double alm_moon_illumination(time_t t, double *phase_deg)
{
    body_t s, m;
    sun_pos(t, &s);
    moon_pos(t, &m);
    double elong = norm360(m.lon - s.lon);
    if (phase_deg) {
        *phase_deg = elong;
    }
    return (1.0 - cosd(elong)) / 2.0;
}
