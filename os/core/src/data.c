#include "ink/data.h"

#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ---- calendar (proleptic Gregorian, no libc time zone state) ---- */

static int64_t days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    int yoe = (int)(y - era * 400);
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

ink_date ink_date_from(int64_t s) {
    int64_t days = s >= 0 ? s / 86400 : -((-s + 86399) / 86400);
    int rem = (int)(s - days * 86400);
    int64_t z = days + 719468;
    int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = (int)(z - era * 146097);
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    ink_date d;
    d.day = doy - (153 * mp + 2) / 5 + 1;
    d.month = mp < 10 ? mp + 3 : mp - 9;
    d.year = (int)(yoe + era * 400) + (d.month <= 2);
    d.hour = rem / 3600;
    d.minute = rem % 3600 / 60;
    d.weekday = (int)(((days % 7) + 7 + 3) % 7); /* 1970-01-01 was a Thursday */
    return d;
}

int64_t ink_date_to(const ink_date *d) {
    return days_from_civil(d->year, d->month, d->day) * 86400 + d->hour * 3600 + d->minute * 60;
}

int32_t ink_day_number(int64_t s) { return (int32_t)(s >= 0 ? s / 86400 : -((-s + 86399) / 86400)); }

const char *ink_weekday_name(int w) {
    static const char *const n[] = { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" };
    return n[((w % 7) + 7) % 7];
}

const char *ink_month_name(int m) {
    static const char *const n[] = { "January", "February", "March", "April", "May", "June", "July",
                                     "August", "September", "October", "November", "December" };
    return n[(m + 11) % 12];
}

int ink_days_in_month(int y, int m) {
    static const uint8_t n[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return n[(m + 11) % 12];
}

/* ---- files ---- */

static char data_dir[INK_PATH_MAX - 40] = ".";

void ink_data_init(const char *dir) {
    snprintf(data_dir, sizeof data_dir, "%s", dir);
    mkdir(data_dir, 0755);
}

const char *ink_data_dir(void) { return data_dir; }

FILE *ink_data_open(const char *name) {
    char path[INK_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", data_dir, name);
    return fopen(path, "rb");
}

bool ink_data_write(const char *name, bool (*write)(FILE *, void *), void *ctx) {
    char path[INK_PATH_MAX], tmp[INK_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", data_dir, name);
    snprintf(tmp, sizeof tmp, "%s/%s~", data_dir, name);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = write(f, ctx);
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok) { remove(tmp); return false; }
    /* FAT has no atomic replace; remove first there. A cut between the two
     * leaves the temporary file, and loaders fall back to defaults. */
    if (rename(tmp, path) != 0) {
        remove(path);
        if (rename(tmp, path) != 0) { remove(tmp); return false; }
    }
    return true;
}

/* Reads "key=value" lines. Returns false at end of file. */
static bool next_pair(FILE *f, char *line, size_t n, char **key, char **value) {
    while (fgets(line, (int)n, f)) {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        *key = line;
        *value = eq + 1;
        return true;
    }
    return false;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- settings ---- */

void ink_settings_load(ink_settings *s) {
    *s = (ink_settings){ .text_size = 1, .margins = 1, .justify = 0, .refresh_pages = 6,
                         .sleep_min = 5, .goal_min = 20, .scale_pct = 0, .clock24 = 1 };
    FILE *f = ink_data_open("settings");
    if (!f) return;
    char line[INK_PATH_MAX + 32], *k, *v;
    while (next_pair(f, line, sizeof line, &k, &v)) {
        if (!strcmp(k, "text_size")) s->text_size = clampi(atoi(v), 0, 3);
        else if (!strcmp(k, "margins")) s->margins = clampi(atoi(v), 0, 2);
        else if (!strcmp(k, "justify")) s->justify = atoi(v) != 0;
        else if (!strcmp(k, "refresh_pages")) s->refresh_pages = clampi(atoi(v), 0, 50);
        else if (!strcmp(k, "sleep_min")) s->sleep_min = clampi(atoi(v), 0, 120);
        else if (!strcmp(k, "goal_min")) s->goal_min = clampi(atoi(v), 0, 600);
        else if (!strcmp(k, "scale_pct")) s->scale_pct = clampi(atoi(v), 0, 300);
        else if (!strcmp(k, "clock24")) s->clock24 = atoi(v) != 0;
        else if (!strcmp(k, "resume")) s->resume = atoi(v) != 0;
        else if (!strcmp(k, "current")) snprintf(s->current, sizeof s->current, "%s", v);
    }
    fclose(f);
}

static bool write_settings(FILE *f, void *ctx) {
    const ink_settings *s = ctx;
    return fprintf(f, "text_size=%d\nmargins=%d\njustify=%d\nrefresh_pages=%d\nsleep_min=%d\n"
                      "goal_min=%d\nscale_pct=%d\nclock24=%d\nresume=%d\ncurrent=%s\n",
                   s->text_size, s->margins, s->justify, s->refresh_pages, s->sleep_min,
                   s->goal_min, s->scale_pct, s->clock24, s->resume, s->current) > 0;
}

bool ink_settings_save(const ink_settings *s) {
    return ink_data_write("settings", write_settings, (void *)s);
}

/* ---- statistics ---- */

void ink_stats_load(ink_stats *s) {
    *s = (ink_stats){ 0 };
    FILE *f = ink_data_open("stats");
    if (!f) return;
    long day;
    unsigned long sec;
    while (fscanf(f, "%ld %lu", &day, &sec) == 2)
        if (day > 0) ink_stats_add(s, (int32_t)day, (uint32_t)sec);
    fclose(f);
    s->dirty = false;
}

static bool write_stats(FILE *f, void *ctx) {
    const ink_stats *s = ctx;
    for (int i = 0; i < INK_STATS_DAYS; i++)
        if (s->day[i] && fprintf(f, "%ld %lu\n", (long)s->day[i], (unsigned long)s->seconds[i]) < 0) return false;
    return true;
}

bool ink_stats_save(ink_stats *s) {
    if (!s->dirty) return true;
    if (!ink_data_write("stats", write_stats, s)) return false;
    s->dirty = false;
    return true;
}

void ink_stats_add(ink_stats *s, int32_t day, uint32_t seconds) {
    if (day <= 0 || !seconds) return;
    int n = 0;
    while (n < INK_STATS_DAYS && s->day[n]) n++;
    for (int i = 0; i < n; i++)
        if (s->day[i] == day) { s->seconds[i] += seconds; s->dirty = true; return; }
    if (n && day < s->day[0] && n == INK_STATS_DAYS) return; /* older than everything kept */
    if (n == INK_STATS_DAYS) {
        memmove(s->day, s->day + 1, sizeof(s->day[0]) * (INK_STATS_DAYS - 1));
        memmove(s->seconds, s->seconds + 1, sizeof(s->seconds[0]) * (INK_STATS_DAYS - 1));
        n--;
    }
    int at = n;
    while (at > 0 && s->day[at - 1] > day) {
        s->day[at] = s->day[at - 1];
        s->seconds[at] = s->seconds[at - 1];
        at--;
    }
    s->day[at] = day;
    s->seconds[at] = seconds;
    s->dirty = true;
}

int ink_stats_minutes(const ink_stats *s, int32_t day) {
    for (int i = 0; i < INK_STATS_DAYS; i++)
        if (s->day[i] == day) return (int)(s->seconds[i] / 60);
    return 0;
}

int ink_stats_streak(const ink_stats *s, int32_t today, int min_minutes) {
    if (min_minutes < 1) min_minutes = 1;
    int32_t day = today;
    if (ink_stats_minutes(s, day) < min_minutes) day--; /* today may still be in progress */
    int streak = 0;
    while (ink_stats_minutes(s, day) >= min_minutes) { streak++; day--; }
    return streak;
}

/* ---- per-book state ---- */

uint32_t ink_path_hash(const char *path) {
    uint32_t h = 2166136261u;
    for (const uint8_t *p = (const uint8_t *)path; *p; p++) h = (h ^ *p) * 16777619u;
    return h;
}

bool ink_book_state_load(const char *path, ink_book_state *st) {
    *st = (ink_book_state){ 0 };
    char name[24];
    snprintf(name, sizeof name, "b%08lx.st", (unsigned long)ink_path_hash(path));
    FILE *f = ink_data_open(name);
    if (!f) return false;
    char line[INK_PATH_MAX + 32], *k, *v;
    bool match = false;
    while (next_pair(f, line, sizeof line, &k, &v)) {
        if (!strcmp(k, "path")) match = !strcmp(v, path);
        else if (!strcmp(k, "title")) snprintf(st->title, sizeof st->title, "%s", v);
        else if (!strcmp(k, "author")) snprintf(st->author, sizeof st->author, "%s", v);
        else if (!strcmp(k, "offset")) st->offset = atol(v);
        else if (!strcmp(k, "size")) st->size = atol(v);
        else if (!strcmp(k, "last")) st->last_s = (int64_t)atoll(v);
        else if (!strcmp(k, "finished")) st->finished = atoi(v) != 0;
    }
    fclose(f);
    if (!match) *st = (ink_book_state){ 0 }; /* hash collision: treat as unread */
    return match;
}

typedef struct { const char *path; const ink_book_state *st; } state_ctx;

static bool write_state(FILE *f, void *ctx) {
    const state_ctx *c = ctx;
    return fprintf(f, "path=%s\ntitle=%s\nauthor=%s\noffset=%ld\nsize=%ld\nlast=%lld\nfinished=%d\n",
                   c->path, c->st->title, c->st->author, c->st->offset, c->st->size,
                   (long long)c->st->last_s, c->st->finished) > 0;
}

bool ink_book_state_save(const char *path, const ink_book_state *st) {
    char name[24];
    snprintf(name, sizeof name, "b%08lx.st", (unsigned long)ink_path_hash(path));
    state_ctx c = { path, st };
    return ink_data_write(name, write_state, &c);
}

/* ---- library ---- */

bool ink_book_kind_of(const char *name, ink_book_kind *kind) {
    const char *dot = strrchr(name, '.');
    if (!dot || name[0] == '.') return false;
    char ext[6] = { 0 };
    for (int i = 0; i < 5 && dot[1 + i]; i++) ext[i] = (char)tolower((unsigned char)dot[1 + i]);
    if (!strcmp(ext, "txt")) { *kind = INK_BOOK_TXT; return true; }
    if (!strcmp(ext, "epub")) { *kind = INK_BOOK_EPUB; return true; }
    return false;
}

void ink_title_from_path(const char *path, char *out, size_t n) {
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    const char *dot = strrchr(base, '.');
    size_t len = dot ? (size_t)(dot - base) : strlen(base);
    if (len >= n) len = n - 1;
    for (size_t i = 0; i < len; i++) out[i] = base[i] == '_' ? ' ' : base[i];
    out[len] = 0;
}

static void add_book(ink_library *lib, const char *path, ink_book_kind kind) {
    if (lib->count == lib->capacity) {
        int cap = lib->capacity ? lib->capacity * 2 : 16;
        if (cap > 512) return;
        ink_book *grown = realloc(lib->books, (size_t)cap * sizeof *grown);
        if (!grown) return;
        lib->books = grown;
        lib->capacity = cap;
    }
    ink_book *b = &lib->books[lib->count++];
    memset(b, 0, sizeof *b);
    snprintf(b->path, sizeof b->path, "%s", path);
    b->kind = (uint8_t)kind;
    ink_book_state st;
    if (ink_book_state_load(path, &st)) {
        snprintf(b->title, sizeof b->title, "%s", st.title);
        snprintf(b->author, sizeof b->author, "%s", st.author);
        b->started = st.size > 0;
        b->finished = (uint8_t)st.finished;
        b->last_s = st.last_s;
        if (st.size > 0) b->percent = (uint8_t)(st.finished ? 100 : (int64_t)st.offset * 100 / st.size);
    }
    if (!b->title[0]) ink_title_from_path(path, b->title, sizeof b->title);
}

static void scan_dir(ink_library *lib, const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    char path[INK_PATH_MAX];
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= sizeof path) continue;
        ink_book_kind kind;
        if (ink_book_kind_of(e->d_name, &kind)) { add_book(lib, path, kind); continue; }
        struct stat st;
        if (depth > 0 && stat(path, &st) == 0 && S_ISDIR(st.st_mode)) scan_dir(lib, path, depth - 1);
    }
    closedir(d);
}

static int fold_cmp(const char *a, const char *b) {
    for (;; a++, b++) {
        int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
        if (ca != cb || !ca) return ca - cb;
    }
}

static int book_cmp(const void *pa, const void *pb) {
    const ink_book *a = pa, *b = pb;
    bool ra = a->started && !a->finished, rb = b->started && !b->finished;
    if (ra != rb) return ra ? -1 : 1;
    if (ra && a->last_s != b->last_s) return a->last_s > b->last_s ? -1 : 1;
    int c = fold_cmp(a->title, b->title);
    return c ? c : strcmp(a->path, b->path);
}

void ink_library_scan(ink_library *lib, const char *books_dir) {
    lib->count = 0;
    scan_dir(lib, books_dir, 1);
    if (lib->count) qsort(lib->books, (size_t)lib->count, sizeof *lib->books, book_cmp);
}

void ink_library_free(ink_library *lib) {
    free(lib->books);
    *lib = (ink_library){ 0 };
}
