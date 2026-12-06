#include "dev_fert.h"
#include "util.h"
#include <math.h>
#include <string.h>

void fert_init(fert_t *f) {
    if (!f) return;
    memset(f, 0, sizeof *f);
    f->nmin = f->pmin = f->kmin = 20;
    f->conc = 5; f->volume = 1;
    f->ratio_n = f->ratio_p = f->ratio_k = 1;
}

static int valid(double v, double max) {
    return isfinite(v) && v >= 0 && v <= max;
}

int fert_make_dose(const fert_t *f, fert_dose_t *out) {
    fert_dose_t dose;
    double sum, mass;
    if (!f || !out || !valid(f->conc, FERT_MAX_CONC) || f->conc == 0 ||
        !valid(f->volume, FERT_MAX_VOLUME) || f->volume == 0 ||
        !valid(f->ratio_n, FERT_MAX_RATIO) || !valid(f->ratio_p, FERT_MAX_RATIO) ||
        !valid(f->ratio_k, FERT_MAX_RATIO)) return -1;
    sum = f->ratio_n + f->ratio_p + f->ratio_k;
    mass = f->conc * f->volume;
    if (sum <= 0 || mass == 0) return -1;
    dose.water = f->volume;
    dose.n = mass * (f->ratio_n / sum);
    dose.p = mass * (f->ratio_p / sum);
    dose.k = mass * (f->ratio_k / sum);
    *out = dose;
    return 0;
}

int fert_set(fert_t *f, const char *key, const char *value) {
    fert_t next;
    fert_dose_t dose;
    double *target;
    if (!f || !key || !value) return -1;
    next = *f;
    if (strcmp(key, "NPK_RATIO") == 0) {
        char text[128], *first, *second;
        size_t len = strlen(value);
        if (len >= sizeof text) return -1;
        memcpy(text, value, len + 1);
        first = strchr(text, ':');
        if (!first) return -1;
        *first++ = '\0';
        second = strchr(first, ':');
        if (!second) return -1;
        *second++ = '\0';
        if (util_parse_double(text, 0, FERT_MAX_RATIO, &next.ratio_n) != 0 ||
            util_parse_double(first, 0, FERT_MAX_RATIO, &next.ratio_p) != 0 ||
            util_parse_double(second, 0, FERT_MAX_RATIO, &next.ratio_k) != 0) return -1;
    } else {
        double max = 100;
        if (strcmp(key, "NMIN") == 0) target = &next.nmin;
        else if (strcmp(key, "PMIN") == 0) target = &next.pmin;
        else if (strcmp(key, "KMIN") == 0) target = &next.kmin;
        else if (strcmp(key, "CONC") == 0) { target = &next.conc; max = FERT_MAX_CONC; }
        else if (strcmp(key, "VOLUME") == 0) { target = &next.volume; max = FERT_MAX_VOLUME; }
        else return -1;
        if (util_parse_double(value, 0, max, target) != 0) return -1;
    }
    if (fert_make_dose(&next, &dose) != 0) return -1;
    *f = next;
    return 0;
}

int fert_decide(const fert_t *f, int64_t now_sec, double n, double p, double k) {
    if (!f || now_sec < 0 || !valid(n, 100) || !valid(p, 100) || !valid(k, 100)) return 0;
    if (f->has_fertilized && (now_sec < f->last_fert_sec ||
        now_sec - f->last_fert_sec < FERT_COOLDOWN_SEC)) return 0;
    return n < f->nmin || p < f->pmin || k < f->kmin;
}

int fert_record(fert_t *f, int64_t now_sec, const fert_dose_t *dose) {
    fert_dose_t total;
    double mass;
    if (!f || !dose || now_sec < 0 ||
        (f->has_fertilized && now_sec < f->last_fert_sec) ||
        !valid(dose->water, FERT_MAX_VOLUME) || dose->water == 0 ||
        !valid(dose->n, FERT_MAX_CONC * FERT_MAX_VOLUME) ||
        !valid(dose->p, FERT_MAX_CONC * FERT_MAX_VOLUME) ||
        !valid(dose->k, FERT_MAX_CONC * FERT_MAX_VOLUME)) return -1;
    mass = dose->n + dose->p + dose->k;
    if (mass <= 0 || mass / dose->water > FERT_MAX_CONC) return -1;
    total.water = f->total.water + dose->water;
    total.n = f->total.n + dose->n;
    total.p = f->total.p + dose->p;
    total.k = f->total.k + dose->k;
    if (!isfinite(total.water) || !isfinite(total.n) || !isfinite(total.p) ||
        !isfinite(total.k)) return -1;
    f->total = total;
    f->has_fertilized = 1;
    f->last_fert_sec = now_sec;
    return 0;
}
