/* SPDX-License-Identifier: MIT */
#include "RadioCore.h"
#include <stdio.h>
#include <string.h>

/* iHeart's stations put a list there: Linkin Park - text="In The End" song_spot="M" length="00:03:34" ... This cuts a down to the artist and says where
 * the song's name is, NULL if there is no such list. The name may have a " of its own, so it ends where the next word=" begins, or the list. */
static char *listed(char *a)
{
    char *v = a;
    while ((v = strstr(v, "text=\"")) && v > a && v[-1] != ' ') v++;
    if (!v) return NULL;
    char *cut = v;
    v += 6;
    for (char *q = v; (q = strchr(q, '"')); q++) {
        const char *k = q + 1 + strspn(q + 1, " "), *w = k + strspn(k, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
        if (*k && (k == q + 1 || w == k || strncmp(w, "=\"", 2))) continue;
        *q = 0;
        while (cut > a && (cut[-1] == ' ' || cut[-1] == '-')) cut--;
        *cut = 0;
        return v;
    }
    return NULL;
}

/* StreamTitle='...'; the title may have a ' of its own, so it ends at '; */
static bool read_title(radio_titles *t)
{
    t->text[t->n] = 0;
    char *a = strstr(t->text, "StreamTitle='");
    if (!a) return false;
    a += 13;
    char *e = strstr(a, "';");
    if (!e) { e = a + strlen(a); if (e > a && e[-1] == '\'') e--; }
    *e = 0;
    const char *song = listed(a);
    snprintf(t->title, sizeof t->title, "%s%s%s", a, song && *a && *song ? " - " : "", song ? song : "");
    return true;
}

size_t radio_sound(radio_titles *t, uint8_t *b, size_t n, bool *news)
{
    size_t out = 0;
    *news = false;
    if (!t->every) return n;
    for (size_t i = 0; i < n;) {
        size_t k = n - i;
        if (t->left) {
            if (k > t->left) k = t->left;
            memcpy(t->text + t->n, b + i, k);
            t->n += (uint32_t)k;
            t->left -= (uint32_t)k;
            if (!t->left && read_title(t)) *news = true;
        } else if (t->sound < t->every) {
            if (k > t->every - t->sound) k = t->every - t->sound;
            memmove(b + out, b + i, k);
            out += k;
            t->sound += (uint32_t)k;
        } else {
            k = 1;
            t->left = b[i] * 16u;   /* at most 4080 */
            t->n = t->sound = 0;
        }
        i += k;
    }
    return out;
}

uint32_t radio_wait(uint32_t tries) { return tries < 5 ? 1100u << tries : 33000; }

void radio_head(uint8_t out[RADIO_HEAD], uint32_t rate, uint8_t bits, bool exact)
{
    memset(out, 0, RADIO_HEAD);
    memcpy(out, "ETALIVE1", 8);
    for (int i = 0; i < 4; i++) out[8 + i] = (uint8_t)(rate >> 8 * i);
    out[12] = bits;
    out[13] = exact;
}
