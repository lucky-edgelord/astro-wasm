/*
 * astro_wasm.c — Authentic WASM port of sweetpotatopress/astro (v0.78.8)
 *
 * Directly ports upstream src/draw.c & src/ui.c visual rendering into a
 * character+ANSI-color framebuffer (no live ncurses required) and links
 * against sweetpotatopress/astro's Swiss Ephemeris 3 (swisseph/) + sepl_18.se3.
 *
 * Original astro (c) 2026 yam lynn (AGPLv3)
 * Swiss Ephemeris 3 (https://github.com/aloistr/swisseph3)
 */

#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include "swephexp.h"

#define ASTRO_VERSION "0.78.8"
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Element / ncurses color pair IDs matching upstream src/ui.h */
#define M_COLOR 1
#define FIRE    2
#define EARTH   3
#define AIR     4
#define WATER   5
#define DIM_COL 6

/* Virtual framebuffer matching upstream wheel + left/right panels */
#define FB_H 40
#define FB_W 138

typedef struct {
    char ch;
    unsigned char color;
    unsigned char bold;
} Cell;

static Cell fb[FB_H][FB_W];

static void fb_clear(void) {
    for (int y = 0; y < FB_H; ++y) {
        for (int x = 0; x < FB_W; ++x) {
            fb[y][x].ch = ' ';
            fb[y][x].color = M_COLOR;
            fb[y][x].bold = 0;
        }
    }
}

static void fb_putch(int y, int x, char ch, int color, int bold) {
    if (y < 0 || y >= FB_H || x < 0 || x >= FB_W) return;
    fb[y][x].ch = ch;
    fb[y][x].color = (unsigned char)color;
    fb[y][x].bold = (unsigned char)bold;
}

static void fb_puts(int y, int x, const char *s, int color, int bold) {
    for (int i = 0; s[i]; ++i) {
        fb_putch(y, x + i, s[i], color, bold);
    }
}

static void fb_printf(int y, int x, int color, int bold, const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    fb_puts(y, x, buf, color, bold);
}

static void fb_flush(void) {
    int cur_col = -1, cur_bold = -1;
    static const char *ANSI_COL[7] = {
        "\x1b[0m",
        "\x1b[37m",   /* M_COLOR: white */
        "\x1b[31m",   /* FIRE:    red */
        "\x1b[32m",   /* EARTH:   green */
        "\x1b[33m",   /* AIR:     yellow */
        "\x1b[34m",   /* WATER:   blue */
        "\x1b[90m",   /* DIM:     bright black */
    };
    static const char *ANSI_BOLD_COL[7] = {
        "\x1b[1m",
        "\x1b[1;37m",
        "\x1b[1;31m",
        "\x1b[1;32m",
        "\x1b[1;33m",
        "\x1b[1;34m",
        "\x1b[1;90m",
    };

    for (int y = 0; y < FB_H; ++y) {
        int last = FB_W - 1;
        while (last >= 0 && fb[y][last].ch == ' ') last--;
        for (int x = 0; x <= last; ++x) {
            int c = fb[y][x].color;
            int b = fb[y][x].bold;
            if (c < 1 || c > 6) c = M_COLOR;
            if (fb[y][x].ch == ' ') {
                putchar(' ');
                continue;
            }
            if (c != cur_col || b != cur_bold) {
                fputs(b ? ANSI_BOLD_COL[c] : ANSI_COL[c], stdout);
                cur_col = c;
                cur_bold = b;
            }
            putchar(fb[y][x].ch);
        }
        if (cur_col != -1) {
            fputs("\x1b[0m", stdout);
            cur_col = -1;
            cur_bold = -1;
        }
        putchar('\n');
    }
}

/* Upstream tables from src/ui.c */
static const int SIGN_ELEM[12] = {
    FIRE, EARTH, AIR, WATER,
    FIRE, EARTH, AIR, WATER,
    FIRE, EARTH, AIR, WATER
};

static const char *ZO_SYM[12] = {
    "ari", "tau", "gem", "can", "leo", "vir",
    "lib", "sco", "sag", "cap", "aqu", "pis"
};
static const char *ZO_NAMES[12] = {
    "Aries", "Taurus", "Gemini", "Cancer", "Leo", "Virgo",
    "Libra", "Scorpio", "Sagittarius", "Capricorn", "Aquarius", "Pisces"
};
static const char *ZO_ABBR[12] = {
    "Ari", "Tau", "Gem", "Can", "Leo", "Vir",
    "Lib", "Sco", "Sag", "Cap", "Aqu", "Pis"
};
static const char *ZO_ELEM_NAME[12] = {
    "Fire", "Earth", "Air", "Water", "Fire", "Earth",
    "Air", "Water", "Fire", "Earth", "Air", "Water"
};
static const int SIGN_RULER[12] = {
    SE_MARS, SE_VENUS, SE_MERCURY, SE_MOON, SE_SUN, SE_MERCURY,
    SE_VENUS, SE_MARS, SE_JUPITER, SE_SATURN, SE_SATURN, SE_JUPITER
};

/* Exact upstream planet sigils from src/ui.c */
static const char *PL_SYM[18] = {
    "(o)", "(()", "(-o<)", "(~:o)", "(o->)", "(\\+)",
    "(h)", "(\\*/)", "(?)", "(P)", "(u)", "(^)",
    "as", "mc", "ds", "ic", "(x)", "(|)"
};
static const char *PL_NAME[12] = {
    "su", "mo", "me", "ve", "ma", "ju",
    "sa", "ur", "ne", "pl", "so", "no"
};
static const char *PL_FULL[12] = {
    "Sun", "Moon", "Mercury", "Venus", "Mars", "Jupiter",
    "Saturn", "Uranus", "Neptune", "Pluto", "S.Node", "N.Node"
};

/* Exact 33 fixed stars from sweetpotatopress/astro src/init.c & sefstars_dat.c */
static const char *FIXED_STARS[33] = {
    "Spica", "Vega", "Fomalhaut", "Deneb", "Alphecca", "Regulus",
    "Arcturus", "Altair", "Antares", "Rigel", "Alnilam", "Menkalinan",
    "Rukbat", "Algol", "Sirius", "Pollux", "Zubeneshamali", "Castor",
    "Bellatrix", "Procyon", "Betelgeuse", "Alpheratz", "Bungula", "Acamar",
    "Denebola", "Zosma", "Alphard", "Aldebaran", "Alcyone", "Algorab",
    "Alkaid", "Deneb Algedi", "Capella"
};

static const int ZR_YEARS[12] = { 15, 8, 20, 25, 19, 20, 8, 15, 12, 27, 30, 12 };

static const char *MOON_PHASES[8] = {
    "new", "crescent", "quarter", "gibbous",
    "full", "2nd gibbous", "2nd quarter", "2nd crescent"
};

static double norm360(double x) {
    while (x >= 360.0) x -= 360.0;
    while (x < 0.0) x += 360.0;
    return x;
}

static void deg_to_dms(double lon, int *sign, int *deg, int *min) {
    lon = norm360(lon);
    *sign = (int)(lon / 30.0);
    if (*sign > 11) *sign = 11;
    double rem = lon - (*sign) * 30.0;
    *deg = (int)rem;
    *min = (int)((rem - *deg) * 60.0 + 0.5);
    if (*min >= 60) {
        *min -= 60;
        (*deg)++;
        if (*deg >= 30) {
            *deg = 0;
            *sign = (*sign + 1) % 12;
        }
    }
}

static double twelfth_part_lon(double lon) {
    int s, d, m;
    deg_to_dms(lon, &s, &d, &m);
    double sign_cusp = floor(norm360(lon) / 30.0) * 30.0;
    double dd = d + m / 60.0;
    return norm360(sign_cusp + 12.0 * dd);
}

static int parse_date(const char *s, int *y, int *m, int *d) {
    return s && sscanf(s, "%d-%d-%d", y, m, d) == 3;
}

static int parse_time(const char *s, int *hh, int *mm) {
    return s && sscanf(s, "%d:%d", hh, mm) == 2;
}

static const char *house_sys_name(char h) {
    switch (h) {
        case 'W': return "whole";
        case 'P': return "placidus";
        case 'K': return "koch";
        case 'O': return "porphyry";
        case 'E': case 'A': return "equal";
        case 'R': return "regiomontanus";
        case 'C': return "campanus";
        case 'B': return "alcabitius";
        case 'M': return "morinus";
        case 'F': return "carter";
        case 'T': return "polich";
        case 'N': return "aries";
        default:  return "whole";
    }
}

static int is_day_chart(double sun_lon, double asc_lon) {
    double diff = norm360(sun_lon - asc_lon);
    return (diff >= 180.0 && diff < 360.0) ? 1 : 0;
}

static const char *moon_phase_str(double elong) {
    int idx = (int)floor(norm360(elong + 22.5) / 45.0) % 8;
    return MOON_PHASES[idx];
}

static void calc_chart_data(
    double jd_ut, double lat, double lon, char hsys,
    double pl_lon[16], double pl_lat[16], double pl_spd[16],
    double cusps[13], double ascmc[10], double lots[7], int *day_flag
) {
    int iflag = SEFLG_SWIEPH | SEFLG_SPEED;
    double xx[6];
    char serr[AS_MAXCH];

    for (int i = 0; i < 12; ++i) {
        int ipl = (i == 10) ? SE_MEAN_NODE : i;
        if (i == 11) ipl = SE_TRUE_NODE;
        memset(xx, 0, sizeof(xx));
        if (swe_calc_ut(jd_ut, ipl, iflag, xx, serr) < 0) {
            pl_lon[i] = pl_lat[i] = pl_spd[i] = 0.0;
        } else {
            pl_lon[i] = norm360(xx[0]);
            pl_lat[i] = xx[1];
            pl_spd[i] = xx[3];
        }
    }
    /* Match upstream: slot 10 is South Node (opposite True Node) */
    pl_lon[10] = norm360(pl_lon[11] + 180.0);
    pl_lat[10] = -pl_lat[11];
    pl_spd[10] = pl_spd[11];

    memset(cusps, 0, sizeof(double) * 13);
    memset(ascmc, 0, sizeof(double) * 10);
    swe_houses_ex(jd_ut, 0, lat, lon, hsys, cusps, ascmc);

    double asc = norm360(ascmc[0]);
    double mc  = norm360(ascmc[1]);
    double dsc = norm360(asc + 180.0);
    double ic  = norm360(mc + 180.0);

    pl_lon[12] = asc; pl_lat[12] = 0; pl_spd[12] = 0;
    pl_lon[13] = mc;  pl_lat[13] = 0; pl_spd[13] = 0;
    pl_lon[14] = dsc; pl_lat[14] = 0; pl_spd[14] = 0;
    pl_lon[15] = ic;  pl_lat[15] = 0; pl_spd[15] = 0;

    *day_flag = is_day_chart(pl_lon[SE_SUN], asc);
    if (*day_flag) {
        lots[0] = norm360(asc + pl_lon[SE_MOON] - pl_lon[SE_SUN]);
        lots[1] = norm360(asc + pl_lon[SE_SUN] - pl_lon[SE_MOON]);
    } else {
        lots[0] = norm360(asc + pl_lon[SE_SUN] - pl_lon[SE_MOON]);
        lots[1] = norm360(asc + pl_lon[SE_MOON] - pl_lon[SE_SUN]);
    }
    lots[2] = norm360(asc + lots[0] - pl_lon[SE_MERCURY]);
    lots[3] = norm360(asc + lots[1] - pl_lon[SE_VENUS]);
    lots[4] = norm360(asc + lots[0] - pl_lon[SE_MARS]);
    lots[5] = norm360(asc + lots[1] - pl_lon[SE_JUPITER]);
    lots[6] = norm360(asc + lots[0] - pl_lon[SE_SATURN]);
}

/* ==== Upstream draw.c port ==== */

static void draw_circle(int cy, int cx, int radius, char ch, int color) {
    int x = 0;
    int y = radius;
    int d = 3 - 2 * radius;
    while (x <= y) {
        fb_putch(cy + y / 2, cx + x, ch, color, 0);
        fb_putch(cy + y / 2, cx - x, ch, color, 0);
        fb_putch(cy - y / 2, cx + x, ch, color, 0);
        fb_putch(cy - y / 2, cx - x, ch, color, 0);

        fb_putch(cy + x / 2, cx + y, ch, color, 0);
        fb_putch(cy + x / 2, cx - y, ch, color, 0);
        fb_putch(cy - x / 2, cx + y, ch, color, 0);
        fb_putch(cy - x / 2, cx - y, ch, color, 0);

        if (d < 0)
            d = d + 4 * x + 6;
        else {
            d = d + 4 * (x - y) + 10;
            y--;
        }
        x++;
    }
}

static void draw_zo_color(int cy, int cx, int radius, double anchor, char ch) {
    int steps = radius * 8;
    if (steps < 360) steps = 360;
    for (int i = 0; i < steps; ++i) {
        double deg = 360.0 * i / steps;
        double rad = deg * M_PI / 180.0;
        int x = cx - (int)(radius * cos(rad));
        int y = cy + (int)(radius * sin(rad) * 0.5);
        double longitude = norm360(deg + anchor);
        int sign = (int)(longitude / 30.0);
        if (sign > 11) sign = 11;
        fb_putch(y, x, ch, SIGN_ELEM[sign], 0);
    }
}

static void draw_line(int y0, int x0, int y1, int x1, char ch, int color) {
    int dx = abs(x1 - x0);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        fb_putch(y0, x0, ch, color, 0);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static char line_char(int y0, int x0, int y1, int x1) {
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    if (dx > dy * 2) return '`';
    if (dy > dx * 2) return '`';
    return '.';
}

static void draw_box(int y, int x, int h, int w, int color) {
    for (int i = 1; i < w - 1; ++i) {
        fb_putch(y, x + i, '-', color, 0);
        fb_putch(y + h - 1, x + i, '-', color, 0);
    }
    for (int j = 1; j < h - 1; ++j) {
        fb_putch(y + j, x, '|', color, 0);
        fb_putch(y + j, x + w - 1, '|', color, 0);
    }
    fb_putch(y, x, '+', color, 0);
    fb_putch(y, x + w - 1, '+', color, 0);
    fb_putch(y + h - 1, x, '+', color, 0);
    fb_putch(y + h - 1, x + w - 1, '+', color, 0);
}

static void cmd_chart(int y, int m, int d, int hh, int mm, double lat, double lon, char hsys) {
    double ut = hh + mm / 60.0;
    double jd_ut = swe_julday(y, m, d, ut, SE_GREG_CAL);
    double pl_lon[16], pl_lat[16], pl_spd[16], cusps[13], ascmc[10], lots[7];
    int day_flag = 1;
    calc_chart_data(jd_ut, lat, lon, hsys, pl_lon, pl_lat, pl_spd, cusps, ascmc, lots, &day_flag);

    fb_clear();

    /* Wheel geometry matching upstream wheel_init() inside 138x40 canvas */
    int cy = 19, cx = 74;
    int full_radius = 32;
    int radius = full_radius - 4;   /* 28 */
    int orad   = radius + 4;        /* 32 */
    int zr     = radius + 3;        /* 31 */
    int hr     = radius;            /* 28 */
    int pr     = full_radius - 9;   /* 23 */
    int ar     = (radius / 2) + 6;  /* 20 */
    int ir     = (radius / 2) - 1;  /* 13 */

    double asc_lon = norm360(ascmc[0]);
    int asc_sign = (int)(asc_lon / 30.0) % 12;
    double sign_cusp[12];
    for (int i = 0; i < 12; ++i)
        sign_cusp[i] = ((asc_sign + i) % 12) * 30.0;

    double anchor = asc_lon;
    if (hsys == 'W') anchor = floor(sign_cusp[0] / 30.0) * 30.0;
    else if (hsys == 'N') anchor = cusps[1];

    /* 1. Outer & zodiac element-colored rings (upstream draw_zo_color) */
    draw_zo_color(cy, cx, orad, anchor, '`');
    draw_zo_color(cy, cx, radius, anchor, '`');
    /* 2. Inner aspect circle (upstream draw_circle) */
    draw_circle(cy, cx, ir, '`', M_COLOR);

    /* 3. House spokes (upstream draw_house) */
    int hd_y[12], hd_x[12], hd_sign[12], hd_deg[12], hd_min[12];
    for (int i = 0; i < 12; ++i) {
        double c_lon = norm360(cusps[i + 1]);
        double rad = (c_lon - anchor) * M_PI / 180.0;
        int ex = cx - (int)(hr * cos(rad));
        int ey = cy + (int)(hr * sin(rad) * 0.5);
        int hx = cx - (int)((hr / 2) * cos(rad));
        int hy = cy + (int)((hr / 2) * sin(rad) * 0.5);
        int dx = ex - hx, dy = ey - hy;
        int dist = (int)sqrt((double)(dx * dx + dy * dy));
        if (dist == 0) dist = 1;
        for (int j = 0; j <= dist; ++j) {
            int px = hx + (dx * j) / dist;
            int py = hy + (dy * j) / dist;
            fb_putch(py, px, '.', DIM_COL, 0);
            if (j == 2) {
                deg_to_dms(c_lon, &hd_sign[i], &hd_deg[i], &hd_min[i]);
                hd_y[i] = py;
                hd_x[i] = px - 2;
            }
        }
    }

    /* 4. Sign labels around zodiac ring (upstream zo_pos) */
    for (int i = 0; i < 12; ++i) {
        int sign = (i + asc_sign) % 12;
        double rad = (sign_cusp[i] + 15.0 - anchor) * M_PI / 180.0;
        int x = cx - (int)(zr * cos(rad));
        int py = cy + (int)(zr * sin(rad) * 0.5);
        if (x > cx) x -= 2;
        if (py > cy) py -= 1;
        fb_puts(py, x, ZO_SYM[sign], SIGN_ELEM[sign], 1);
    }

    /* 5. Sign divider ticks (upstream draw_zo_line) */
    for (int i = 0; i < 12; ++i) {
        double rad = (sign_cusp[i] - anchor) * M_PI / 180.0;
        int ex = cx - (int)(orad * cos(rad));
        int ey = cy + (int)(orad * sin(rad) * 0.5);
        int hx = cx - (int)((zr - 2) * cos(rad));
        int hy = cy + (int)((zr - 2) * sin(rad) * 0.5);
        int dx = ex - hx, dy = ey - hy;
        int dist = (int)sqrt((double)(dx * dx + dy * dy));
        if (dist == 0) dist = 1;
        for (int j = 0; j <= dist; ++j) {
            fb_putch(hy + (dy * j) / dist, hx + (dx * j) / dist, '.', DIM_COL, 0);
        }
    }

    /* 6. Force-directed planet label repulsion (upstream planet_pos) */
    double adj[16];
    for (int i = 0; i < 16; ++i) adj[i] = pl_lon[i];
    for (int iter = 0; iter < 64; ++iter) {
        double max_chg = 0.0;
        for (int i = 0; i < 12; ++i) {
            double cur = adj[i], off = 0.0;
            for (int j = 0; j < 12; ++j) {
                if (i == j) continue;
                double sdist = adj[j] - cur;
                while (sdist > 180.0) sdist -= 360.0;
                while (sdist < -180.0) sdist += 360.0;
                double adist = fabs(sdist);
                if (adist < 11.0) {
                    double strength = (11.0 - adist) / 11.0;
                    int place = (sdist > 0.0) ? -1 : 1;
                    off += 4.0 * strength * place;
                }
            }
            double nl = norm360(cur + off);
            double chg = fabs(nl - cur);
            if (chg > max_chg) max_chg = chg;
            adj[i] = nl;
        }
        if (max_chg < 0.1) break;
    }

    int pl_x_in[16], pl_y_in[16];
    for (int i = 0; i < 16; ++i) {
        int rad_use = (i >= 12) ? ar : pr;
        double rad = (adj[i] - anchor) * M_PI / 180.0;
        double cos_r = cos(rad), sin_r = sin(rad);
        int sym_len = (int)strlen(PL_SYM[i]);
        int px = (cx - (int)(rad_use * cos_r)) - sym_len / 2;
        int deg_x = (cx - (int)(rad_use * cos_r)) - 2;
        int py = cy + (int)(rad_use * sin_r * 0.5);

        pl_x_in[i] = cx - (int)((ir - 1) * cos_r);
        pl_y_in[i] = cy + (int)((ir - 1) * sin_r * 0.5);
        int x_m = cx - (int)((ir + 1) * cos_r);
        int y_m = cy + (int)((ir + 1) * sin_r * 0.5);

        int s, deg, min;
        deg_to_dms(pl_lon[i], &s, &deg, &min);
        fb_printf(py - 1, deg_x, SIGN_ELEM[s], 0, "%d*%02d", deg, min);
        fb_puts(py, px, PL_SYM[i], M_COLOR, 1);

        if (i <= SE_PLUTO) {
            fb_putch(y_m, x_m, '+', M_COLOR, 0);
            if (pl_spd[i] < 0.0) {
                fb_putch(py, px - 1, 'r', FIRE, 1);
            }
        }
    }

    /* 7. Aspect lines inside inner circle (upstream draw_aspect) */
    const double aspects[4] = { 60.0, 90.0, 120.0, 180.0 };
    const int asp_col[4]    = { EARTH, FIRE, WATER, FIRE };
    for (int i = 0; i <= SE_PLUTO; ++i) {
        for (int j = i + 1; j <= SE_PLUTO; ++j) {
            double diff = fmod(fabs(pl_lon[i] - pl_lon[j]), 360.0);
            if (diff > 180.0) diff = 360.0 - diff;
            int si, di, mi, sj, dj, mj;
            deg_to_dms(pl_lon[i], &si, &di, &mi);
            deg_to_dms(pl_lon[j], &sj, &dj, &mj);
            int deg_diff = abs(di - dj);
            char ch = line_char(pl_y_in[i], pl_x_in[i], pl_y_in[j], pl_x_in[j]);
            if ((pl_spd[i] > pl_spd[j] && di <= dj) || (pl_spd[j] > pl_spd[i] && dj <= di))
                ch = '+';
            for (int c = 0; c < 4; ++c) {
                if (fabs(diff - aspects[c]) <= 7.0 && deg_diff <= 7) {
                    draw_line(pl_y_in[i], pl_x_in[i], pl_y_in[j], pl_x_in[j], ch, asp_col[c]);
                }
            }
        }
    }

    /* 8. House cusp degree labels for non-Whole-Sign (upstream draw_hd) */
    if (hsys != 'W' && hsys != 'N') {
        for (int i = 0; i < 12; ++i) {
            if (hsys == 'M' || (i != 0 && i != 3 && i != 6 && i != 9)) {
                fb_printf(hd_y[i], hd_x[i], SIGN_ELEM[hd_sign[i]], 0, "%d*%02d", hd_deg[i], hd_min[i]);
            }
        }
    }

    /* 9. Left Panel (matching upstream LWIN table) */
    draw_box(0, 0, 38, 35, DIM_COL);
    fb_printf(1, 2, AIR, 1, "astro %s", ASTRO_VERSION);
    fb_printf(1, 21, DIM_COL, 0, "swisseph 3");
    fb_puts(2, 1, "---------------------------------", DIM_COL, 0);
    fb_puts(3, 2, "pl  sym    deg   sg r   dodek", M_COLOR, 1);
    fb_puts(4, 1, "---------------------------------", DIM_COL, 0);

    int row = 5;
    for (int i = 0; i < 12; ++i) {
        int s, deg, min, ds, dd, dm;
        deg_to_dms(pl_lon[i], &s, &deg, &min);
        deg_to_dms(twelfth_part_lon(pl_lon[i]), &ds, &dd, &dm);
        int col = SIGN_ELEM[s];
        char rch = (pl_spd[i] < 0.0 && i >= 2 && i <= 9) ? 'r' : ' ';
        fb_printf(row, 2, M_COLOR, 0, "%-2s", PL_NAME[i]);
        fb_printf(row, 6, M_COLOR, 1, "%-5s", PL_SYM[i]);
        fb_printf(row, 12, col, 0, "%2d*%02d", deg, min);
        fb_printf(row, 18, col, 1, "%s", ZO_SYM[s]);
        if (rch == 'r') fb_putch(row, 22, 'r', FIRE, 1);
        fb_printf(row, 24, SIGN_ELEM[ds], 0, "%s %2d*%02d", ZO_SYM[ds], dd, dm);
        row++;
    }

    fb_puts(row++, 1, "---------------------------------", DIM_COL, 0);
    for (int i = 12; i < 16; ++i) {
        int s, deg, min;
        deg_to_dms(pl_lon[i], &s, &deg, &min);
        fb_printf(row, 2, M_COLOR, 0, "%-2s", PL_SYM[i]);
        fb_printf(row, 12, SIGN_ELEM[s], 0, "%2d*%02d", deg, min);
        fb_printf(row, 18, SIGN_ELEM[s], 1, "%s", ZO_SYM[s]);
        fb_printf(row, 24, DIM_COL, 0, "%6.2f", pl_lon[i]);
        row++;
    }

    fb_puts(row++, 1, "---------------------------------", DIM_COL, 0);
    int fs, fd, fm, ss, sd, sm;
    deg_to_dms(lots[0], &fs, &fd, &fm);
    deg_to_dms(lots[1], &ss, &sd, &sm);
    fb_puts(row, 2, "fortune", M_COLOR, 0);
    fb_printf(row, 12, SIGN_ELEM[fs], 0, "%2d*%02d %s", fd, fm, ZO_SYM[fs]);
    row++;
    fb_puts(row, 2, "spirit", M_COLOR, 0);
    fb_printf(row, 12, SIGN_ELEM[ss], 0, "%2d*%02d %s", sd, sm, ZO_SYM[ss]);
    row++;

    fb_puts(row++, 1, "---------------------------------", DIM_COL, 0);
    fb_puts(row++, 2, "elements & aspects", M_COLOR, 1);
    fb_puts(row, 2, "fire ", FIRE, 1);
    fb_puts(row, 8, "earth ", EARTH, 1);
    fb_puts(row, 15, "air ", AIR, 1);
    fb_puts(row, 20, "water", WATER, 1);
    row++;
    fb_puts(row, 2, "60 ", EARTH, 0);
    fb_puts(row, 6, "90 ", FIRE, 0);
    fb_puts(row, 10, "120 ", WATER, 0);
    fb_puts(row, 15, "180", FIRE, 0);
    fb_puts(row, 20, "+ applying", M_COLOR, 0);
    row += 2;

    fb_puts(row++, 2, "antiscia (sun/moon/asc):", DIM_COL, 0);
    int ant_idx[3] = { SE_SUN, SE_MOON, 12 };
    const char *ant_lbl[3] = { "su", "mo", "as" };
    for (int k = 0; k < 3; ++k) {
        int as, ad, am, cs, cd, cm;
        deg_to_dms(norm360(180.0 - pl_lon[ant_idx[k]]), &as, &ad, &am);
        deg_to_dms(norm360(360.0 - pl_lon[ant_idx[k]]), &cs, &cd, &cm);
        fb_printf(row, 2, M_COLOR, 0, "%s", ant_lbl[k]);
        fb_printf(row, 6, SIGN_ELEM[as], 0, "ant %s %2d*%02d", ZO_SYM[as], ad, am);
        fb_printf(row, 20, SIGN_ELEM[cs], 0, "can %s %2d*%02d", ZO_SYM[cs], cd, cm);
        row++;
    }
    fb_puts(row++, 1, "---------------------------------", DIM_COL, 0);
    fb_puts(row++, 2, "sepl_18.se3 (1800-2400 AD)", DIM_COL, 0);
    fb_puts(row, 2, "wasm32-unknown-wasi", DIM_COL, 0);

    /* 10. Top-right status bar (matching upstream draw.c status bar) */
    fb_puts(1, FB_W - 22, "----------------------", DIM_COL, 0);
    fb_putch(0, FB_W - 22, ':', DIM_COL, 0);
    fb_printf(0, FB_W - 20, M_COLOR, 1, "chart 1 : %s", day_flag ? "day" : "ngt");

    /* 11. Bottom-right RWIN info panel (matching upstream RWIN) */
    int rx = FB_W - 28, ry = 27;
    draw_box(ry, rx, 11, 28, DIM_COL);
    double elong = norm360(pl_lon[SE_MOON] - pl_lon[SE_SUN]);
    fb_printf(ry + 1, rx + 2, M_COLOR, 1, "%04d-%02d-%02d %02d:%02d utc", y, m, d, hh, mm);
    fb_printf(ry + 2, rx + 2, DIM_COL, 0, "lat %+7.3f", lat);
    fb_printf(ry + 3, rx + 2, DIM_COL, 0, "lon %+7.3f", lon);
    fb_printf(ry + 4, rx + 2, AIR, 0, "jd  %.3f", jd_ut);
    fb_printf(ry + 5, rx + 2, M_COLOR, 0, "hsys: %s (%c)", house_sys_name(hsys), hsys);
    fb_printf(ry + 6, rx + 2, M_COLOR, 0, "sect: %s", day_flag ? "day" : "night");
    fb_printf(ry + 7, rx + 2, WATER, 1, "moon: %s", moon_phase_str(elong));
    fb_printf(ry + 8, rx + 2, DIM_COL, 0, "elong: %.1f deg", elong);
    fb_printf(ry + 9, rx + 2, EARTH, 0, "astro v%s wasm", ASTRO_VERSION);

    fb_flush();
}

static void cmd_stars(int y, int m, int d, int hh, int mm) {
    double ut = hh + mm / 60.0;
    double jd_ut = swe_julday(y, m, d, ut, SE_GREG_CAL);
    char serr[AS_MAXCH];
    double xx[6];
    printf("\x1b[1;33m  fixed stars (sweetpotatopress/astro 33-star list) — %04d-%02d-%02d %02d:%02d UTC\x1b[0m\n", y, m, d, hh, mm);
    printf("\x1b[90m  -----------------------------------------------------------------\x1b[0m\n");
    for (int i = 0; i < 33; ++i) {
        char name[128];
        snprintf(name, sizeof(name), "%s", FIXED_STARS[i]);
        memset(xx, 0, sizeof(xx));
        int ret = swe_fixstar2_ut(name, jd_ut, SEFLG_SWIEPH, xx, serr);
        if (ret < 0) {
            printf("  %-18s  [unavailable]\n", FIXED_STARS[i]);
            continue;
        }
        int s, deg, min;
        deg_to_dms(xx[0], &s, &deg, &min);
        int col = 30 + (SIGN_ELEM[s] == FIRE ? 1 : SIGN_ELEM[s] == EARTH ? 2 : SIGN_ELEM[s] == AIR ? 3 : 4);
        printf("  %-18s  \x1b[%dm%s %02d*%02d\x1b[0m  (lon %7.3f, lat %+6.2f)\n",
               FIXED_STARS[i], col, ZO_SYM[s], deg, min, norm360(xx[0]), xx[1]);
    }
}

static void cmd_aspects(int y, int m, int d, int hh, int mm, double lat, double lon) {
    double ut = hh + mm / 60.0;
    double jd_ut = swe_julday(y, m, d, ut, SE_GREG_CAL);
    double pl_lon[16], pl_lat[16], pl_spd[16], cusps[13], ascmc[10], lots[7];
    int day_flag = 1;
    calc_chart_data(jd_ut, lat, lon, 'W', pl_lon, pl_lat, pl_spd, cusps, ascmc, lots, &day_flag);

    const double asp_ang[5] = { 0, 60, 90, 120, 180 };
    const char *asp_name[5] = { "conj (0)", "sext (60)", "squr (90)", "trin (120)", "oppo (180)" };
    const int asp_ansi[5]   = { 37, 32, 31, 34, 31 };
    const double asp_orb[5] = { 8.0, 5.0, 7.0, 7.0, 8.0 };

    printf("\x1b[1;33m  major ptolemaic aspects — %04d-%02d-%02d %02d:%02d UTC\x1b[0m\n", y, m, d, hh, mm);
    printf("\x1b[90m  -----------------------------------------------------\x1b[0m\n");
    int count = 0;
    for (int i = 0; i < 10; ++i) {
        for (int j = i + 1; j < 10; ++j) {
            double diff = fabs(norm360(pl_lon[i] - pl_lon[j]));
            if (diff > 180.0) diff = 360.0 - diff;
            for (int a = 0; a < 5; ++a) {
                double orb = fabs(diff - asp_ang[a]);
                if (orb <= asp_orb[a]) {
                    printf("  %-8s %-5s \x1b[%dm%-11s\x1b[0m %-8s %-5s  orb %4.2f\n",
                           PL_FULL[i], PL_SYM[i], asp_ansi[a], asp_name[a], PL_FULL[j], PL_SYM[j], orb);
                    count++;
                    break;
                }
            }
        }
    }
    if (!count) printf("  No major aspects within orb.\n");
}

static void cmd_houses(int y, int m, int d, int hh, int mm, double lat, double lon, char hsys) {
    double ut = hh + mm / 60.0;
    double jd_ut = swe_julday(y, m, d, ut, SE_GREG_CAL);
    double cusps[13], ascmc[10];
    memset(cusps, 0, sizeof(cusps));
    memset(ascmc, 0, sizeof(ascmc));
    swe_houses_ex(jd_ut, 0, lat, lon, hsys, cusps, ascmc);

    printf("\x1b[1;33m  house cusps (%s '%c') — %04d-%02d-%02d %02d:%02d UTC (%.2f, %.2f)\x1b[0m\n",
           house_sys_name(hsys), hsys, y, m, d, hh, mm, lat, lon);
    printf("\x1b[90m  --------------------------------------------------------------\x1b[0m\n");
    for (int h = 1; h <= 12; ++h) {
        int s, deg, min;
        deg_to_dms(cusps[h], &s, &deg, &min);
        int col = 30 + (SIGN_ELEM[s] == FIRE ? 1 : SIGN_ELEM[s] == EARTH ? 2 : SIGN_ELEM[s] == AIR ? 3 : 4);
        printf("  house %2d:  \x1b[%dm%-11s %02d*%02d\x1b[0m  (%-5s, ruler: %s)\n",
               h, col, ZO_NAMES[s], deg, min, ZO_ELEM_NAME[s], PL_FULL[SIGN_RULER[s]]);
    }
}

static void cmd_lots(int y, int m, int d, int hh, int mm, double lat, double lon) {
    double ut = hh + mm / 60.0;
    double jd_ut = swe_julday(y, m, d, ut, SE_GREG_CAL);
    double pl_lon[16], pl_lat[16], pl_spd[16], cusps[13], ascmc[10], lots[7];
    int day_flag = 1;
    calc_chart_data(jd_ut, lat, lon, 'W', pl_lon, pl_lat, pl_spd, cusps, ascmc, lots, &day_flag);

    const char *lot_names[7] = {
        "lot of fortune (x)", "lot of spirit (|)", "lot of necessity",
        "lot of eros", "lot of courage", "lot of victory", "lot of nemesis"
    };
    printf("\x1b[1;33m  hellenistic lots (%s sect) — %04d-%02d-%02d %02d:%02d UTC\x1b[0m\n",
           day_flag ? "day" : "night", y, m, d, hh, mm);
    printf("\x1b[90m  -------------------------------------------------------\x1b[0m\n");
    for (int i = 0; i < 7; ++i) {
        int s, deg, min;
        deg_to_dms(lots[i], &s, &deg, &min);
        int col = 30 + (SIGN_ELEM[s] == FIRE ? 1 : SIGN_ELEM[s] == EARTH ? 2 : SIGN_ELEM[s] == AIR ? 3 : 4);
        printf("  %-22s  \x1b[%dm%-11s %02d*%02d\x1b[0m\n", lot_names[i], col, ZO_NAMES[s], deg, min);
    }
}

static void cmd_eclipse(int y, int m, int d) {
    double jd_ut = swe_julday(y, m, d, 0.0, SE_GREG_CAL);
    double tret[10];
    char serr[AS_MAXCH];
    int ry, rm, rd;
    double rh;

    printf("\x1b[1;33m  upcoming eclipses from %04d-%02d-%02d (Swiss Ephemeris 3 / sepl_18.se3)\x1b[0m\n", y, m, d);
    printf("\x1b[90m  ------------------------------------------------------------------\x1b[0m\n");
    memset(tret, 0, sizeof(tret));
    if (swe_sol_eclipse_when_glob(jd_ut, SEFLG_SWIEPH, 0, tret, 0, serr) >= 0) {
        swe_revjul(tret[0], SE_GREG_CAL, &ry, &rm, &rd, &rh);
        printf("  next solar eclipse:  %04d-%02d-%02d %02d:%02d UTC  (JD %.4f)\n",
               ry, rm, rd, (int)rh, (int)((rh - (int)rh) * 60.0), tret[0]);
    } else {
        printf("  next solar eclipse:  err (%s)\n", serr);
    }
    memset(tret, 0, sizeof(tret));
    if (swe_lun_eclipse_when(jd_ut, SEFLG_SWIEPH, 0, tret, 0, serr) >= 0) {
        swe_revjul(tret[0], SE_GREG_CAL, &ry, &rm, &rd, &rh);
        printf("  next lunar eclipse:  %04d-%02d-%02d %02d:%02d UTC  (JD %.4f)\n",
               ry, rm, rd, (int)rh, (int)((rh - (int)rh) * 60.0), tret[0]);
    } else {
        printf("  next lunar eclipse:  err (%s)\n", serr);
    }
}

static void cmd_zr(int y, int m, int d, int hh, int mm, double lat, double lon) {
    double ut = hh + mm / 60.0;
    double jd_ut = swe_julday(y, m, d, ut, SE_GREG_CAL);
    double pl_lon[16], pl_lat[16], pl_spd[16], cusps[13], ascmc[10], lots[7];
    int day_flag = 1;
    calc_chart_data(jd_ut, lat, lon, 'W', pl_lon, pl_lat, pl_spd, cusps, ascmc, lots, &day_flag);

    int start_sign = (int)(lots[1] / 30.0) % 12;
    printf("\x1b[1;33m  zodiacal releasing (L1 from spirit) — start %04d-%02d-%02d (%s)\x1b[0m\n",
           y, m, d, ZO_NAMES[start_sign]);
    printf("\x1b[90m  -------------------------------------------------------------\x1b[0m\n");
    double cur_jd = jd_ut;
    for (int i = 0; i < 12; ++i) {
        int s = (start_sign + i) % 12;
        int yrs = ZR_YEARS[s];
        int ry, rm, rd;
        double rh;
        swe_revjul(cur_jd, SE_GREG_CAL, &ry, &rm, &rd, &rh);
        int col = 30 + (SIGN_ELEM[s] == FIRE ? 1 : SIGN_ELEM[s] == EARTH ? 2 : SIGN_ELEM[s] == AIR ? 3 : 4);
        printf("  L1 \x1b[%dm%-11s\x1b[0m  %2d yrs  starts %04d-%02d-%02d  (ruler: %s)\n",
               col, ZO_NAMES[s], yrs, ry, rm, rd, PL_FULL[SIGN_RULER[s]]);
        cur_jd += yrs * 360.0;
    }
}

static void cmd_firdaria(int y, int m, int d, int hh, int mm, double lat, double lon) {
    double ut = hh + mm / 60.0;
    double jd_ut = swe_julday(y, m, d, ut, SE_GREG_CAL);
    double pl_lon[16], pl_lat[16], pl_spd[16], cusps[13], ascmc[10], lots[7];
    int day_flag = 1;
    calc_chart_data(jd_ut, lat, lon, 'W', pl_lon, pl_lat, pl_spd, cusps, ascmc, lots, &day_flag);

    const char *day_lords[9] = { "Sun", "Venus", "Mercury", "Moon", "Saturn", "Jupiter", "Mars", "N.Node", "S.Node" };
    const int day_yrs[9]     = { 10, 8, 13, 9, 11, 12, 7, 3, 2 };
    const char *ngt_lords[9] = { "Moon", "Saturn", "Jupiter", "Mars", "N.Node", "S.Node", "Sun", "Venus", "Mercury" };
    const int ngt_yrs[9]     = { 9, 11, 12, 7, 3, 2, 10, 8, 13 };

    printf("\x1b[1;33m  firdaria time lords (%s sect) — start %04d-%02d-%02d\x1b[0m\n",
           day_flag ? "day" : "night", y, m, d);
    printf("\x1b[90m  -------------------------------------------------\x1b[0m\n");
    int age = 0;
    for (int i = 0; i < 9; ++i) {
        const char *lord = day_flag ? day_lords[i] : ngt_lords[i];
        int yrs = day_flag ? day_yrs[i] : ngt_yrs[i];
        printf("  %-8s  %2d yrs   ages %2d -> %2d  (%04d - %04d)\n",
               lord, yrs, age, age + yrs, y + age, y + age + yrs);
        age += yrs;
    }
}

static void print_help(void) {
    printf("astro %s — WebAssembly port of sweetpotatopress/astro (Swiss Ephemeris 3)\n", ASTRO_VERSION);
    printf("Usage:\n");
    printf("  astro [chart] [YYYY-MM-DD] [HH:MM] [lat] [lon] [house]  Upstream wheel + panels\n");
    printf("  astro stars   [YYYY-MM-DD] [HH:MM]                      33 fixed stars (swe_fixstar2_ut)\n");
    printf("  astro aspects [YYYY-MM-DD] [HH:MM] [lat] [lon]          Major Ptolemaic aspects\n");
    printf("  astro houses  [YYYY-MM-DD] [HH:MM] [lat] [lon] [sys]    House cusps (W/P/K/O/E/R/C/B/M)\n");
    printf("  astro lots    [YYYY-MM-DD] [HH:MM] [lat] [lon]          7 Hellenistic lots\n");
    printf("  astro eclipse [YYYY-MM-DD]                              Next solar & lunar eclipses\n");
    printf("  astro zr      [YYYY-MM-DD] [HH:MM] [lat] [lon]          Zodiacal Releasing (L1)\n");
    printf("  astro firdaria[YYYY-MM-DD] [HH:MM] [lat] [lon]          Firdaria time lords\n");
    printf("  astro -v                                                Print version\n");
    printf("  astro -h                                                Show this help\n");
    printf("\nDefaults: Ann Arbor, MI (42.2808, -83.7430), Whole Sign ('W')\n");
}

int main(int argc, char *argv[]) {
    swe_set_ephe_path("/ephe");
    int y = 2026, m = 12, d = 23, hh = 19, mm = 52;
    {
        time_t now = time(NULL);
        struct tm *utc = gmtime(&now);
        if (utc) {
            y = utc->tm_year + 1900;
            m = utc->tm_mon + 1;
            d = utc->tm_mday;
            hh = utc->tm_hour;
            mm = utc->tm_min;
        }
    }
    double lat = 42.2808, lon = -83.7430;
    char hsys = 'W';

    if (argc >= 2 && (strcmp(argv[1], "-v") == 0 || strcmp(argv[1], "--version") == 0)) {
        puts(ASTRO_VERSION);
        return 0;
    }
    if (argc >= 2 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "help") == 0)) {
        print_help();
        return 0;
    }

    const char *cmd = (argc >= 2) ? argv[1] : "chart";
    int argi = 2;
    if (argc >= 2 && parse_date(argv[1], &y, &m, &d)) {
        cmd = "chart";
        argi = 2;
    } else if (argc >= 3 && parse_date(argv[2], &y, &m, &d)) {
        argi = 3;
    }
    if (argi < argc && parse_time(argv[argi], &hh, &mm)) argi++;
    if (argi < argc) { lat = atof(argv[argi]); argi++; }
    if (argi < argc) { lon = atof(argv[argi]); argi++; }
    if (argi < argc && argv[argi][0] != '\0') { hsys = argv[argi][0]; }

    if (strcmp(cmd, "chart") == 0) cmd_chart(y, m, d, hh, mm, lat, lon, hsys);
    else if (strcmp(cmd, "stars") == 0) cmd_stars(y, m, d, hh, mm);
    else if (strcmp(cmd, "aspects") == 0) cmd_aspects(y, m, d, hh, mm, lat, lon);
    else if (strcmp(cmd, "houses") == 0) cmd_houses(y, m, d, hh, mm, lat, lon, hsys);
    else if (strcmp(cmd, "lots") == 0) cmd_lots(y, m, d, hh, mm, lat, lon);
    else if (strcmp(cmd, "eclipse") == 0) cmd_eclipse(y, m, d);
    else if (strcmp(cmd, "zr") == 0) cmd_zr(y, m, d, hh, mm, lat, lon);
    else if (strcmp(cmd, "firdaria") == 0) cmd_firdaria(y, m, d, hh, mm, lat, lon);
    else {
        printf("astro: unknown subcommand '%s'\n", cmd);
        print_help();
        return 1;
    }
    swe_close();
    return 0;
}
