#include <stdio.h>

/* Stubs so Swiss Ephemeris links without the 28 MB embedded sepl_12/sepl_18
 * binary arrays and automatically falls back to the built-in Moshier
 * analytical ephemeris (3000 BCE - 3000 CE, sub-arcminute precision). */
const unsigned char _binary_sepl_18_se3_start[1] = { 0 };
const unsigned char *_binary_sepl_18_se3_end = _binary_sepl_18_se3_start;
const unsigned char _binary_sepl_12_se3_start[1] = { 0 };
const unsigned char *_binary_sepl_12_se3_end = _binary_sepl_12_se3_start;

/* wasi-libc omits tmpfile(); Swiss Ephemeris only calls it for embedded se3
 * streams which are stubbed out above. */
FILE *tmpfile(void) { return NULL; }
