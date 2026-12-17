#ifndef NULLCYCLE_POLICY_H
#define NULLCYCLE_POLICY_H

/* Host experiments only. Never execute floating-point code in kernel context. */
#include <stdbool.h>
#include <stddef.h>

enum metric { LATENCY, ENERGY, MEMORY, OVERHEAD, THROUGHPUT, METRICS };

struct profile {
    double weight[METRICS];
    double scale[METRICS];
    unsigned required;             /* hard upper bounds, lower for throughput */
    double limit[METRICS];
};

struct observation {
    double value[METRICS];
    bool valid;                    /* caller verified correctness and safety */
};

/* A zero weight drops that metric for every option. Unknown readings are NaN. */
bool objective(const struct profile *p, const struct observation *x, double *score);

/* Return n if no feasible option exists. Retain a feasible incumbent on ties.
 * switch_cost and margin are in normalized score units over horizon windows. */
size_t choose(const struct profile *p, const struct observation options[], size_t n,
              size_t incumbent, unsigned horizon, double switch_cost, double margin);

#endif
