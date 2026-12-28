/* SPDX-License-Identifier: MIT */
#include "../RadioCore.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* A station's bytes: sound that counts up, a title after every `every` bytes. */
static size_t station(uint8_t *b, uint32_t every, const char *const *titles, int n)
{
    size_t k = 0;
    uint8_t x = 0;
    for (int i = 0; i < n; i++) {
        for (uint32_t j = 0; j < every; j++) b[k++] = x++;
        size_t len = (strlen(titles[i]) + 15) / 16;
        b[k++] = (uint8_t)len;
        memset(b + k, 0, len * 16);
        memcpy(b + k, titles[i], strlen(titles[i]));
        k += len * 16;
    }
    return k;
}

int main(void)
{
    static const char *const t[] = { "StreamTitle='Miles Davis - So What';StreamUrl='x';", "", "StreamTitle='It's Only a Paper Moon';", "StreamTitle='';", "StreamUrl='y';" };
    static const char *const want[] = { "Miles Davis - So What", "It's Only a Paper Moon", "" };
    static uint8_t all[8000];
    size_t n = station(all, 1000, t, 5);
    for (size_t step = 1; step < 1300; step += step < 40 ? 1 : 97) {   /* cut anywhere */
        radio_titles r = { .every = 1000 };
        uint8_t x = 0;
        size_t sound = 0;
        int got = 0;
        for (size_t i = 0; i < n; i += step) {
            size_t k = n - i < step ? n - i : step;
            uint8_t *b = malloc(k);   /* so that a byte too far is found */
            memcpy(b, all + i, k);
            bool news;
            size_t m = radio_sound(&r, b, k, &news);
            for (size_t j = 0; j < m; j++) assert(b[j] == x++);
            sound += m;
            if (news) { assert(got < 3); if (step < 17) assert(!strcmp(r.title, want[got])); got++; }
            free(b);
        }
        assert(sound == 5000 && (step > 16 || got == 3));
    }
    puts("ok   titles are taken out of the sound, wherever it is cut");

    /* what real stations sent on 2026-12-27, shortened */
    static const char *const real[][2] = {
        { "StreamTitle='Linkin Park - text=\"In The End\" song_spot=\"M\" MediaBaseId=\"1085550\" amgTrackId=\"-1\" amgArtworkURL=\"https://i.iheart.com/v3/catalog/track/26977574?ops=fit(200,200),format(%22jpeg%22)\" spotInstanceId=\"0\"';", "Linkin Park - In The End" },
        { "StreamTitle='CA$H OUT - text=\"Cashin' Out\" song_spot=\"M\" spEventID=\"033f\" ';", "CA$H OUT - Cashin' Out" },
        { "StreamTitle='title=\"The End Of You\",artist=\"POPPY / AMY LEE / COURTNEY LAPLANTE\",url=\"song_spot=\"F\" MediaBaseId=\"0\" amgArtworkURL=\"null\" spotInstanceId=\"6aef1f87\"\"';", "POPPY / AMY LEE / COURTNEY LAPLANTE - The End Of You" },
        { "StreamTitle='title=\"DCNYE Dick Clark NYE Promos Bcast NYE 8p\",artist=\"null\",url=\"song_spot=\"F\" MediaBaseId=\"0\"\"';", "" },
        { "StreamTitle=' - text=\"BUSTER-KISO-CHRP-103124-LINER A-7\" song_spot=\"T\" spotInstanceId=\"-1\" ';", "" },
        { "StreamTitle='* - text=\"WMKS-CHRP-082624-LINER G-1\" song_spot=\"T\" ';", "" },
        { "StreamTitle='Chicago's #1 Hit Music Station - text=\"103.5 Kiss FM\" song_spot=\"T\" MediaBaseId=\"0\"';", "" },
        { "StreamTitle=' - text=\"Spot Block End\" amgTrackId=\"9876543\" length=\"00:00:00\"';", "" },
        { "StreamTitle='adContext=\"aHR0cHM6Ly9uMmZhLWUy=\"';", "" },
        { "StreamTitle=' - text=\"AT40_1977_2_YE\" artist=\"\" song_spot=\"\" length=\"03:06:45\" amgArtworkURL=\"\"';", "" },
        { "StreamTitle='Clean Bandit x Chl\xc3\xb6""e x Omah Lay - Company';json='{}';", "Clean Bandit x Chl\xc3\xb6""e x Omah Lay - Company" },
        { "StreamTitle='';StreamUrl='';adw_ad='true';durationMilliseconds='4911';", "" },
        /* and made up */
        { "StreamTitle='A - text=\"The \"Real\" Thing\" song_spot=\"M\"';", "A - The \"Real\" Thing" }, { "StreamTitle='A - text=\"\" song_spot=\"M\"';", "" },
        { "StreamTitle='A - text=\"half", "A - text=\"half" }, { "StreamTitle='A - context=\"B\"';", "A - context=\"B\"" }, { "StreamTitle='No end'", "No end" } };
    for (size_t i = 0; i < sizeof real / sizeof *real; i++) {
        static uint8_t one[2000];
        radio_titles r = { .every = 1 };
        bool news;
        size_t k = station(one, 1, &real[i][0], 1);
        assert(radio_sound(&r, one, k, &news) == 1 && news);
        if (strcmp(r.title, real[i][1])) { printf("FAIL %s\n  is read as %s\n", real[i][0], r.title); return 1; }
    }
    puts("ok   real stations' titles, iHeart's lists among them");

    static uint8_t big[1 + 1 + 4080];
    big[0] = 7; big[1] = 255;
    memset(big + 2, 'a', 4080);
    memcpy(big + 2, "StreamTitle='", 13);
    radio_titles r = { .every = 1 };
    bool news;
    assert(radio_sound(&r, big, sizeof big, &news) == 1 && news && strlen(r.title) == sizeof r.title - 1);
    puts("ok   the longest title, without an end, stays in its place");
    r = (radio_titles){ 0 };
    assert(radio_sound(&r, big, 100, &news) == 100 && !news);
    puts("ok   a station without titles is all sound");

    assert(radio_wait(0) == 1100 && radio_wait(1) == 2200 && radio_wait(4) == 17600 && radio_wait(5) == 33000 && radio_wait(4000000000u) == 33000);
    puts("ok   a lost station is asked less and less often");
    uint8_t h[RADIO_HEAD];
    radio_head(h, 44100, 24, false);
    assert(!memcmp(h, "ETALIVE1\x44\xac\0\0\x18\0\0\0", 16));
    puts("ok   the head for the player");
    return 0;
}
