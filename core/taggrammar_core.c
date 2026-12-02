#include "taggrammar_core.h"
#include <stdint.h>
#include <string.h>

/* Decode strictly so offsets always fall on UTF-8 scalar boundaries. */
static size_t tg_utf8(const unsigned char *s, size_t n, uint32_t *cp) {
    uint32_t v; size_t k, i;
    if (!n || s[0] == 0) return 0;
    if (s[0] < 0x80) { *cp = s[0]; return 1; }
    if (s[0] >= 0xc2 && s[0] <= 0xdf) { k = 2; v = s[0] & 31u; }
    else if (s[0] >= 0xe0 && s[0] <= 0xef) { k = 3; v = s[0] & 15u; }
    else if (s[0] >= 0xf0 && s[0] <= 0xf4) { k = 4; v = s[0] & 7u; }
    else return 0;
    if (k > n) return 0;
    for (i = 1; i < k; ++i) {
        if ((s[i] & 0xc0u) != 0x80u) return 0;
        v = (v << 6) | (s[i] & 63u);
    }
    if ((k == 3 && v < 0x800) || (k == 4 && v < 0x10000) ||
        (v >= 0xd800 && v <= 0xdfff) || v > 0x10ffff) return 0;
    *cp = v; return k;
}
static int tg_kind(uint32_t c) {
    if (c >= '0' && c <= '9') return TG_DIGITS;
    if (c >= 128 || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return TG_LETTERS;
    return TG_SEPARATOR;
}
int tg_tokenize(const char *name, size_t length, tg_piece *pieces, size_t capacity, size_t *count) {
    size_t pos = 0, used = 0, start = 0, width; uint32_t cp; int kind = 0, next;
    if (!name || !length || !count || (!pieces && capacity)) return TG_INVALID;
    while (pos < length) {
        width = tg_utf8((const unsigned char *)name + pos, length - pos, &cp);
        if (!width) return TG_INVALID;
        next = tg_kind(cp);
        if (kind && (next != kind || next == TG_SEPARATOR)) {
            if (used < capacity) { pieces[used].offset = start; pieces[used].length = pos - start; pieces[used].kind = kind; }
            ++used; start = pos;
        }
        kind = next; pos += width;
    }
    if (used < capacity) { pieces[used].offset = start; pieces[used].length = pos - start; pieces[used].kind = kind; }
    ++used; *count = used; return used > capacity ? TG_NO_SPACE : TG_OK;
}
int tg_check_shape(const char *name, size_t length, const char *pattern, size_t pattern_length, int *matches) {
    size_t x = 0, y = 0, wx, wy, nx, ny, sx, sy, ignored; uint32_t cx, cy; int kx, ky;
    if (!name || !pattern || !length || !pattern_length || !matches) return TG_INVALID;
    if (tg_tokenize(name, length, NULL, 0, &ignored) != TG_NO_SPACE ||
        tg_tokenize(pattern, pattern_length, NULL, 0, &ignored) != TG_NO_SPACE) return TG_INVALID;
    *matches = 0;
    while (x < length && y < pattern_length) {
        wx = tg_utf8((const unsigned char *)name + x, length - x, &cx);
        wy = tg_utf8((const unsigned char *)pattern + y, pattern_length - y, &cy);
        if (!wx || !wy) return TG_INVALID;
        kx = tg_kind(cx); ky = tg_kind(cy); nx = x + wx; ny = y + wy; sx = sy = 1;
        if (kx != TG_SEPARATOR) while (nx < length) {
            size_t w = tg_utf8((const unsigned char *)name + nx, length - nx, &cx);
            if (!w) return TG_INVALID;
            if (tg_kind(cx) != kx) break;
            nx += w; ++sx;
        }
        if (ky != TG_SEPARATOR) while (ny < pattern_length) {
            size_t w = tg_utf8((const unsigned char *)pattern + ny, pattern_length - ny, &cy);
            if (!w) return TG_INVALID;
            if (tg_kind(cy) != ky) break;
            ny += w; ++sy;
        }
        if (kx != ky || sx != sy || (kx == TG_SEPARATOR && (nx - x != ny - y || memcmp(name + x, pattern + y, nx - x)))) return TG_OK;
        x = nx; y = ny;
    }
    *matches = x == length && y == pattern_length; return TG_OK;
}
int tg_skeleton(const char *name, size_t length, char *out, size_t capacity, size_t *out_length) {
    size_t i = 0, w; uint32_t cp; unsigned char c;
    if (!name || !length || !out_length || (!out && capacity)) return TG_INVALID;
    while (i < length) {
        w = tg_utf8((const unsigned char *)name + i, length - i, &cp);
        if (!w) return TG_INVALID;
        i += w;
    }
    *out_length = length; if (capacity <= length) return TG_NO_SPACE;
    for (i = 0; i < length; ++i) {
        c = (unsigned char)name[i]; if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (c == 'o') c = '0'; else if (c == 'i' || c == 'l') c = '1';
        else if (c == 's') c = '5'; else if (c == 'b') c = '8'; else if (c == 'z') c = '2';
        out[i] = (char)c;
    }
    out[length] = 0; return TG_OK;
}
int tg_distance(const char *a, size_t al, const char *b, size_t bl, size_t bound, size_t *ws, size_t wn, size_t *distance) {
    size_t i, j, ao, bo, aw, bw, prev_ao = 0, prev_bo, x, y, z;
    size_t *p2, *p1, *cur, *tmp, cols; uint32_t ac, bc, ap = 0, bp;
    if (!a || !b || !ws || !distance || bound == SIZE_MAX || bl > (SIZE_MAX / 3) - 1) return TG_INVALID;
    ao = 0; while (ao < al) { aw = tg_utf8((const unsigned char *)a + ao, al - ao, &ac); if (!aw) return TG_INVALID; ao += aw; }
    bo = 0; while (bo < bl) { bw = tg_utf8((const unsigned char *)b + bo, bl - bo, &bc); if (!bw) return TG_INVALID; bo += bw; }
    cols = bl + 1; if (wn < 3 * cols) return TG_NO_SPACE;
    p2 = ws; p1 = ws + cols; cur = ws + 2 * cols;
    j = 0; bo = 0; p1[0] = 0;
    while (bo < bl) { bw = tg_utf8((const unsigned char *)b + bo, bl - bo, &bc); if (!bw) return TG_INVALID; bo += bw; ++j; p1[j] = j; }
    i = 0; ao = 0;
    while (ao < al) {
        aw = tg_utf8((const unsigned char *)a + ao, al - ao, &ac); if (!aw) return TG_INVALID;
        ++i; cur[0] = i; bo = 0; j = 0; prev_bo = 0; bp = 0;
        while (bo < bl) {
            bw = tg_utf8((const unsigned char *)b + bo, bl - bo, &bc);
            ++j; x = p1[j] + 1; y = cur[j - 1] + 1; z = p1[j - 1] + (ac != bc);
            cur[j] = x < y ? x : y; if (z < cur[j]) cur[j] = z;
            if (i > 1 && j > 1 && ac == bp && ap == bc && p2[j - 2] + 1 < cur[j]) cur[j] = p2[j - 2] + 1;
            prev_bo = bo; (void)prev_bo; bp = bc; bo += bw;
        }
        tmp = p2; p2 = p1; p1 = cur; cur = tmp; prev_ao = ao; (void)prev_ao; ap = ac; ao += aw;
    }
    *distance = p1[j] > bound ? bound + 1 : p1[j]; return TG_OK;
}
