#include "policy.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    struct profile p = {.weight = {1,1,1,1,1}, .scale = {10,20,30,40,50}};
    struct observation x[] = {{{10,20,30,40,50}, true}, {{5,40,15,40,100}, true}};
    double j;
    assert(objective(&p, x, &j) && fabs(j - 0.6) < 1e-12);
    assert(objective(&p, x + 1, &j) && fabs(j - 0.4) < 1e-12);
    assert(choose(&p, x, 2, 0, 1, 0.25, 0) == 0);
    assert(choose(&p, x, 2, 0, 2, 0.25, 0) == 1);
    assert(choose(&p, x, 2, 0, 2, 0.25, 0.2) == 0);
    p.weight[ENERGY] = 10;
    assert(choose(&p, x, 2, 1, 1, 0, 0) == 0);
    p.required = 1u << MEMORY;
    p.limit[MEMORY] = 16;
    assert(choose(&p, x, 2, 0, 1, 100, 0) == 1);
    p.limit[MEMORY] = 14;
    assert(choose(&p, x, 2, 0, 1, 0, 0) == 2);
    p.required = 1u << THROUGHPUT;
    p.limit[THROUGHPUT] = 90;
    assert(choose(&p, x, 2, 0, 1, 0, 0) == 1);
    x[1].valid = false;
    assert(choose(&p, x, 2, 0, 1, 0, 0) == 2);
    x[1].valid = true;
    x[1].value[ENERGY] = NAN;
    assert(!objective(&p, x + 1, &j));
    p.weight[ENERGY] = 0;
    assert(objective(&p, x + 1, &j) && j == 0);
    p.required = 1u << ENERGY;
    assert(!objective(&p, x + 1, &j));
    p.required = 0;
    x[1] = x[0];
    assert(choose(&p, x, 2, 1, 1, 0, 0) == 1);
    assert(choose(&p, x, 2, 0, 0, 0, 0) == 2);
    assert(choose(&p, x, 2, 0, 1, NAN, 0) == 2);
    x[1].value[THROUGHPUT] = 0;
    assert(!objective(&p, x + 1, &j));
    p.scale[MEMORY] = 0;
    assert(!objective(&p, x, &j));
    p.scale[MEMORY] = 30;
    p.weight[OVERHEAD] = -1;
    assert(!objective(&p, x, &j));
    p = (struct profile){0};
    assert(!objective(&p, x, &j));
    /* Exhaust the small integer case against explicit total cost per option. */
    p = (struct profile){.weight = {1}, .scale = {1}};
    for (unsigned a = 0; a <= 8; ++a)
        for (unsigned b = 0; b <= 8; ++b)
            for (unsigned h = 1; h <= 5; ++h)
                for (unsigned cost = 0; cost <= 8; ++cost) {
                    x[0].value[LATENCY] = a;
                    x[1].value[LATENCY] = b;
                    size_t want = h * b + cost + 1 < h * a ? 1 : 0;
                    assert(choose(&p, x, 2, 0, h, cost, 1) == want);
                }
    puts("PASS objective, missing readings, constraints and switching");
}
