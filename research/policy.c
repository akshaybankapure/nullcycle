#include "policy.h"
#include <math.h>

static bool nonnegative(double x)
{
    return isfinite(x) && x >= 0;
}

bool objective(const struct profile *p, const struct observation *x, double *score)
{
    if (!x->valid || p->required >> METRICS)
        return false;
    double sum = 0, total = 0;
    for (unsigned i = 0; i < METRICS; ++i) {
        double w = p->weight[i], v = x->value[i];
        if (!nonnegative(w))
            return false;
        bool bounded = (p->required & (1u << i)) != 0;
        if (!bounded && w == 0)
            continue;
        if (!nonnegative(v) || (i == THROUGHPUT && v == 0))
            return false;
        if (bounded && (!nonnegative(p->limit[i]) ||
                        (i == THROUGHPUT ? v < p->limit[i] : v > p->limit[i])))
            return false;
        if (w == 0)
            continue;
        if (!isfinite(p->scale[i]) || p->scale[i] <= 0)
            return false;
        sum += (i == THROUGHPUT ? -w : w) * (v / p->scale[i]);
        total += w;
    }
    if (!isfinite(sum) || !isfinite(total) || total == 0 || !isfinite(sum / total))
        return false;
    *score = sum / total;
    return true;
}

size_t choose(const struct profile *p, const struct observation options[], size_t n,
              size_t incumbent, unsigned horizon, double switch_cost, double margin)
{
    if (!horizon || !nonnegative(switch_cost) || !nonnegative(margin) ||
        !isfinite(switch_cost + margin))
        return n;
    size_t best = n;
    double minimum = 0, current = 0;
    bool can_stay = false;
    for (size_t i = 0; i < n; ++i) {
        double cost;
        if (!objective(p, &options[i], &cost))
            continue;
        if (i == incumbent) {
            current = cost;
            can_stay = true;
        }
        if (best == n || cost < minimum) {
            best = i;
            minimum = cost;
        }
    }
    if (can_stay && current - minimum <= (switch_cost + margin) / horizon)
        return incumbent;
    return best;
}
