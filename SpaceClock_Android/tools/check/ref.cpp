#include <math.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#define MIN_VALID_EPOCH 1700000000L
struct IonoReading {
    double fof2;   // MHz, NAN if missing
    double mufd;   // MHz, NAN if missing
    double foe;    // MHz, NAN if missing
};

static double clamp_double(double val, double min_val, double max_val)
{
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

// Daytime multiplier of foE: 0.92 base + seasonal part (0.05 in mid January ... 0.15 in mid July)
// + logarithmic SFI part (above SFI 80, no upper limit). doy = day of year 1..366 (<= 0: unknown,
// then the annual mean 0.10 is used); sfi <= 0 means unknown: no SFI part.
// The LUF means "the lowest frequency usable on ANY path": the base 0.92 (it was 1.70 for a single typical
// path) was calibrated against ITU-R P.533 (lowest LUF over 24 paths: 8 azimuths x 800/1800/3500 km around
// the QTH, 100 W isotropic, SNR >= 10 dB in 2.4 kHz, months 1,2,4,5,7,8,10,11, SFI 80..150, 47 daytime points,
// mean error 0.5 MHz). The shortest and westernmost paths set that minimum, hence the lower multiplier.
static float lufMultiplier(int doy, float sfi)
{
    const float mBase   = 0.92f;
    const float mSeason = (doy > 0) ? 0.10f + 0.05f * sinf(2.0f * (float)M_PI * ((float)doy - 105.0f) / 365.0f) : 0.10f;
    float mSfi = 0.0f;
    if (sfi > 80.0f) mSfi = 0.11f * logf(sfi / 80.0f);
    return mBase + mSeason + mSfi;
}

// Day of year used for the seasonal part of the multiplier: seasons are swapped on the southern hemisphere.
// 0 = unknown (RTC not set): lufMultiplier() then uses the annual mean.
static int lufDoy(float latDeg, const struct tm *u)
{
    if (u == nullptr) return 0;
    int doy = u->tm_yday + 1;
    if (!isnan(latDeg) && latDeg < 0.0f) doy += 183;
    return doy;
}

// Propagation ceiling: LUF never exceeds the MUF (or, when only foF2 is known, 2.8 * foF2).
static float lufCeiling(float luf, float mufd, float fof2)
{
    if (!isnan(mufd) && mufd > 0.0f)       return (luf > mufd) ? mufd : luf;
    if (!isnan(fof2) && fof2 > 0.0f)       { const float approxMuf = fof2 * 2.8f; return (luf > approxMuf) ? approxMuf : luf; }
    return luf;
}

// LUF from a measured foE (shown as "LUF"): multiplier(doy, SFI) * foE, at most 25 MHz and at most the MUF.
// No lower limit. NAN when foE is missing. Unknown SFI (sfi <= 0): LUF_SFI_DEFAULT is used.
#define LUF_SFI_DEFAULT 100.0f
static double estimate_luf(const IonoReading *r, int doy, float sfi)
{
    if (r == NULL || isnan(r->foe) || r->foe <= 0.0) return NAN;
    if (!(sfi > 0.0f)) sfi = LUF_SFI_DEFAULT;                  // SFI unknown: assume a medium flux
    double est = (double)lufMultiplier(doy, sfi) * r->foe;
    if (est > 25.0) est = 25.0;                 // upper sanity limit only
    return (double)lufCeiling((float)est, (float)r->mufd, (float)r->fof2);
}

static bool timeIsValid(time_t t)
{
    return t >= MIN_VALID_EPOCH;
}

// Solar zenith angle [rad] at a place and time (NOAA approximation, good to about 1 degree)
static float solarZenithRad(float latDeg, float lonDeg, time_t t)
{
    struct tm u;
    gmtime_r(&t, &u);
    const float hours = u.tm_hour + u.tm_min / 60.0f + u.tm_sec / 3600.0f;
    const float g = 2.0f * (float)M_PI / 365.0f * (u.tm_yday + (hours - 12.0f) / 24.0f);   // fractional year [rad]
    const float eqtMin = 229.18f * (0.000075f + 0.001868f * cosf(g) - 0.032077f * sinf(g)
                                    - 0.014615f * cosf(2 * g) - 0.040849f * sinf(2 * g));  // equation of time
    const float decl = 0.006918f - 0.399912f * cosf(g) + 0.070257f * sinf(g)
                       - 0.006758f * cosf(2 * g) + 0.000907f * sinf(2 * g)
                       - 0.002697f * cosf(3 * g) + 0.00148f * sinf(3 * g);                 // solar declination [rad]
    const float solarTime = hours + lonDeg / 15.0f + eqtMin / 60.0f;                       // true solar time [h]
    const float hourAngle = (solarTime - 12.0f) * 15.0f * (float)M_PI / 180.0f;
    const float lat = latDeg * (float)M_PI / 180.0f;
    float cz = sinf(lat) * sinf(decl) + cosf(lat) * cosf(decl) * cosf(hourAngle);
    if (cz > 1.0f) cz = 1.0f;
    if (cz < -1.0f) cz = -1.0f;
    return acosf(cz);
}

// ---- Night-time LUF base (used when foE is missing) ------------------------------------------------
// Lowest frequency at which the natural radio noise (atmospheric + galactic, ITU-R P.372-15, no man-made
// noise) drops to a fixed reference level. The level was chosen so that a January night (22-03 LMT)
// gives 1.5 MHz (63.72 dB above kT0b, 1 Hz). The table was generated with the ITU reference code
// (github.com/ITU-R-Study-Group-3/ITU-R-HF, P372) for one place, one row per P.372 season, one column per UT hour.
// It is a RELATIVE scale (noise-limited frequency), not a measured LUF. P.372 itself has only four
// seasons (Dec-Feb, Mar-May, Jun-Aug, Sep-Nov) and four-hour time blocks (sharp drop after 03 LMT); the
// values are interpolated linearly between the full hours and smoothly between the seasons (see below). Spread of the real noise (deciles) is about +-8 dB, i.e. a factor 2 in frequency.
//
// Data: Central Europe (Krakow, 50.04 N, 19.95 E). The table is for the QTH, not for the ionosonde.
// For another place regenerate it, or use the commented Orleans (central France, 47.90 N, 1.91 E)
// table below (same reference level; there P.372 gives almost the same noise in summer and in winter).
// The table values are used as they are (no lower or upper limit): before dawn they fall to about 0.3 MHz.

static const float NIGHT_LUF_TABLE[4][24] = {
//   UT hour:      0     1     2     3     4     5     6     7     8     9    10    11    12    13    14    15    16    17    18    19    20    21    22    23
    { 1.57f, 1.44f, 1.29f, 1.09f, 0.99f, 0.87f, 0.72f, 0.32f, 0.32f, 0.32f, 0.32f, 0.32f, 0.44f, 0.50f, 0.54f, 0.57f, 0.80f, 0.94f, 1.06f, 1.15f, 1.32f, 1.45f, 1.57f, 1.68f },   // winter (Dec-Feb)
    { 1.22f, 1.06f, 0.87f, 0.46f, 0.45f, 0.42f, 0.39f, 0.35f, 0.42f, 0.45f, 0.48f, 0.49f, 0.80f, 0.93f, 1.02f, 1.09f, 1.24f, 1.38f, 1.52f, 1.65f, 1.59f, 1.52f, 1.44f, 1.36f },   // spring (Mar-May)
    { 2.50f, 2.11f, 1.61f, 0.73f, 0.69f, 0.65f, 0.58f, 0.45f, 0.75f, 0.84f, 0.90f, 0.95f, 1.30f, 1.52f, 1.68f, 1.82f, 2.16f, 2.47f, 2.73f, 2.97f, 2.94f, 2.91f, 2.87f, 2.84f },   // summer (Jun-Aug)
    { 2.11f, 1.83f, 1.46f, 0.80f, 0.74f, 0.68f, 0.59f, 0.38f, 0.40f, 0.41f, 0.42f, 0.43f, 0.75f, 0.88f, 0.97f, 1.05f, 1.80f, 2.20f, 2.51f, 2.76f, 2.67f, 2.57f, 2.46f, 2.34f },   // autumn (Sep-Nov)
};

// Orleans (central France, 47.90 N, 1.91 E): replace the table above by this one (uncomment, same layout).
// static const float NIGHT_LUF_TABLE[4][24] = {
//    { 1.90f, 1.75f, 1.59f, 1.39f, 1.12f, 1.01f, 0.89f, 0.73f, 0.33f, 0.34f, 0.34f, 0.35f, 0.35f, 0.56f, 0.65f, 0.72f, 0.78f, 1.08f, 1.28f, 1.44f, 1.58f, 1.67f, 1.75f, 1.82f },   // winter (Dec-Feb)
//    { 1.62f, 1.44f, 1.24f, 0.99f, 0.46f, 0.45f, 0.42f, 0.39f, 0.35f, 0.37f, 0.39f, 0.40f, 0.41f, 0.52f, 0.58f, 0.63f, 0.66f, 1.03f, 1.25f, 1.44f, 1.60f, 1.60f, 1.61f, 1.61f },   // spring (Mar-May)
//    { 1.41f, 1.26f, 1.11f, 0.91f, 0.55f, 0.52f, 0.49f, 0.46f, 0.39f, 0.40f, 0.42f, 0.43f, 0.44f, 0.57f, 0.64f, 0.69f, 0.73f, 1.03f, 1.22f, 1.38f, 1.52f, 1.49f, 1.47f, 1.44f },   // summer (Jun-Aug)
//    { 2.00f, 1.80f, 1.57f, 1.27f, 0.77f, 0.72f, 0.66f, 0.58f, 0.40f, 0.41f, 0.42f, 0.44f, 0.44f, 0.71f, 0.82f, 0.91f, 0.98f, 1.46f, 1.77f, 2.01f, 2.22f, 2.17f, 2.12f, 2.06f },   // autumn (Sep-Nov)
// };

// Smooth seasons: P.372 has four seasons that change abruptly on 1 March, 1 June, 1 September and 1 December
// (the evening value jumps by up to 1.35 MHz). Here the neighbouring seasons are blended with a smooth
// (cosine) transition of +-NIGHT_LUF_BLEND_DAYS around each of these dates, so the result is continuous for
// every day of the year and equals the P.372 table outside the transitions.
#define NIGHT_LUF_BLEND_DAYS 15
static const int NIGHT_SEASON_START[4] = { 60, 152, 244, 335 };   // day of year of 1 Mar, 1 Jun, 1 Sep, 1 Dec

// Season rows of the table: 0 = winter, 1 = spring, 2 = summer, 3 = autumn.
// doy: day of year of the UT date, 1..366. Returns the two seasons to blend and the weight of the second one.
static void nightSeasons(int doy, int *s0, int *s1, float *w)
{
    if (doy < 1) doy = 1;
    int base = 0;                                                       // winter: 1 Dec .. 28 Feb
    if      (doy >= NIGHT_SEASON_START[3]) base = 0;
    else if (doy >= NIGHT_SEASON_START[2]) base = 3;
    else if (doy >= NIGHT_SEASON_START[1]) base = 2;
    else if (doy >= NIGHT_SEASON_START[0]) base = 1;
    *s0 = *s1 = base;
    *w = 0.0f;
    for (int i = 0; i < 4; i++) {
        int dist = doy - NIGHT_SEASON_START[i];                         // days after the season change
        if (dist < -200) dist += 365;                                   // 1 Dec seen from early January
        if (dist > 200)  dist -= 365;                                   // 1 Mar seen from late December
        if (dist > -NIGHT_LUF_BLEND_DAYS && dist < NIGHT_LUF_BLEND_DAYS) {
            const int next = (i + 1) % 4;
            const float x = ((float)dist + NIGHT_LUF_BLEND_DAYS) / (2.0f * NIGHT_LUF_BLEND_DAYS);   // 0..1
            *s0 = (next + 3) % 4;
            *s1 = next;
            *w  = x * x * (3.0f - 2.0f * x);                            // smoothstep
            return;
        }
    }
}

// doy: day of year of the UT date 1..366, utHour: 0..23.99 (UT, with minutes); k, sfi: NAN if unknown.
// The corrections below (geomagnetic K, high solar flux) are added to the table value.
static float nightLufBase(int doy, float utHour, float k, float sfi)
{
    if (utHour < 0.0f) utHour = 0.0f;
    int h0 = (int)utHour;
    if (h0 > 23) h0 = 23;
    const int h1 = (h0 + 1) % 24;
    const float fr = utHour - (float)h0;

    int s0, s1;
    float w;
    nightSeasons(doy, &s0, &s1, &w);
    const float *r0 = NIGHT_LUF_TABLE[s0];
    const float *r1 = NIGHT_LUF_TABLE[s1];
    const float v0 = r0[h0] + (r0[h1] - r0[h0]) * fr;                   // linear interpolation between hours
    const float v1 = r1[h0] + (r1[h1] - r1[h0]) * fr;
    float luf = v0 + (v1 - v0) * w;                                     // smooth season change

    if (!isnan(k) && k > 2.0f)       luf += 0.25f * (k - 2.0f);   // geomagnetic disturbance
    if (!isnan(sfi) && sfi > 120.0f) luf += 0.15f;                // high solar flux
    return luf;
}

// LUF when foE is not available (shown as "*LUF"):
//   LUF = max( night base, multiplier(doy, SFI) * foE_model ),  foE_model = 1.70 * (cos(z) + 0.04)^0.25 * SFI^0.140
//   always limited to the MUF; z = solar zenith angle at the ionosonde.
// foE_model was fitted to the foE measurements of Pruhonice (PQ052) and Sopron (SO148) of 2021, 2025 and 2026
// (about 190000 readings with confidence score CS > 50) against the 10.7 cm flux (DRAO, interpolated to the
// time of each reading); one common K and q for both stations (mean error 0.16..0.18 MHz against the method
// with foE; Pruhonice alone would give K = 1.53, q = 0.154, Sopron alone K = 1.93, q = 0.12). The 0.04 offset
// extends the day branch slightly beyond the geometric horizon (the E layer is still lit at z = 85..92 deg).
// The multiplier is the same as in estimate_luf() (with foE), so both methods use one scale.
#define LUF_FOE_K        1.70f
#define LUF_FOE_COS_OFF  0.04f
#define LUF_FOE_SFI_EXP  0.140f
// The last known SFI/K are used even when older than INDICES_STALE_MS. Daytime without any SFI
// gives NAN (shown as "--"); at night SFI is not required. NAN also if no position / no RTC.
static float lufWithoutFoe(float latDeg, float lonDeg, int sfi, int k, float fof2, float mufd, time_t now)
{
    if (isnan(latDeg) || isnan(lonDeg) || !timeIsValid(now)) return NAN;
    const float c = cosf(solarZenithRad(latDeg, lonDeg, now)) + LUF_FOE_COS_OFF;

    struct tm u;
    gmtime_r(&now, &u);
    const int doy = lufDoy(latDeg, &u);

    const float sfiF = (sfi > 0) ? (float)sfi : NAN;
    const float kF   = (k >= 0) ? (float)k : NAN;
    float luf = nightLufBase(u.tm_yday + 1, (float)u.tm_hour + (float)u.tm_min / 60.0f + (float)u.tm_sec / 3600.0f, kF, sfiF);

    if (c > 0.0f) {                                           // sun above the (extended) horizon
        if (isnan(sfiF)) return NAN;
        const float foeModel = LUF_FOE_K * sqrtf(sqrtf(c)) * powf(sfiF, LUF_FOE_SFI_EXP);   // c^0.25
        const float day = lufMultiplier(doy, sfiF) * foeModel;
        if (day > luf) luf = day;
    }

    return lufCeiling(luf, mufd, fof2);                       // never above the propagation ceiling
}

int main(int argc, char **argv) {
    for (int i = 1; i + 7 < argc + 0; i += 8) {
        time_t t = atol(argv[i]); float lat = atof(argv[i+1]), lon = atof(argv[i+2]); int sfi = atoi(argv[i+3]), k = atoi(argv[i+4]);
        float fof2 = atof(argv[i+5]), mufd = atof(argv[i+6]), foe = atof(argv[i+7]);
        struct tm u; gmtime_r(&t, &u);
        float a = lufWithoutFoe(lat, lon, sfi, k, fof2, mufd, t);
        IonoReading r = { fof2, mufd, foe };
        float b = (float)estimate_luf(&r, lufDoy(lat, &u), sfi);
        printf("%.4f %.4f\n", a, b);
    }
}
