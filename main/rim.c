/*
 * MontanaTime: touch position on the rim -> alarm time. Plain C, tested on a
 * PC (test/rim_test.c).
 *
 * The dial has noon at the top and midnight at the bottom, 15 degrees an
 * hour, clockwise. A touch counts as "on the rim" from a little inside the
 * moon arc out to the edge of the glass.
 */
#include <math.h>

#include "app.h"

#define RIM_INNER_PX 300 /* the arcs start at 328; fingers land a little inside */
#define RIM_OUTER_PX 440 /* the panel ends at 400; allow for touch overshoot */

bool mt_rim_to_alarm(int dx, int dy, int *hour, int *min)
{
    long r2 = (long)dx * dx + (long)dy * dy;
    if (r2 < (long)RIM_INNER_PX * RIM_INNER_PX || r2 > (long)RIM_OUTER_PX * RIM_OUTER_PX) {
        return false;
    }
    /* Clockwise from the top, in degrees: 0 at noon, 180 at midnight. */
    double angle = atan2((double)dx, (double)-dy) * 180.0 / 3.14159265358979323846;
    double hours = angle / 15.0 + 12.0; /* 0..24 */
    int half_hours = (int)lround(hours * 2.0) % 48;
    if (half_hours < 0) {
        half_hours += 48;
    }
    *hour = half_hours / 2;
    *min = (half_hours % 2) * 30;
    return true;
}
