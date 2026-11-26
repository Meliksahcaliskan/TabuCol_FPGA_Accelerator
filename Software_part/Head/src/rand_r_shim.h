/* Force-included by build_bench.sh. HEAD's tabouSearch.cpp uses the POSIX
 * rand_r(), which MinGW (Windows) does not provide. On Windows this maps it
 * to a local copy of the classic re-entrant LCG (glibc's rand_r algorithm,
 * giving values in [0, 32767] like MinGW's RAND_MAX). On Linux nothing
 * changes. Results are reproducible per seed on each platform, but not
 * identical between platforms. */
#ifndef HEAD_RAND_R_SHIM_H
#define HEAD_RAND_R_SHIM_H
#if defined(_WIN32)
#include <stdlib.h>
static inline int head_rand_r(unsigned int *seed) {
    unsigned int next = *seed;
    int result;
    next *= 1103515245; next += 12345;
    result = (unsigned int)(next / 65536) % 2048;
    next *= 1103515245; next += 12345;
    result <<= 10; result ^= (unsigned int)(next / 65536) % 1024;
    next *= 1103515245; next += 12345;
    result <<= 10; result ^= (unsigned int)(next / 65536) % 1024;
    *seed = next;
    return (int)((unsigned int)result % ((unsigned int)RAND_MAX + 1u));
}
#define rand_r head_rand_r
#endif
#endif
