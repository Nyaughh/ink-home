/* Persistent state: settings, reading statistics, per-book positions and the
 * library scan. Everything is small text files under the platform's data_dir,
 * written to a temporary name and renamed so a power cut never corrupts them. */
#ifndef INK_DATA_H
#define INK_DATA_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INK_PATH_MAX 256

/* ---- calendar ---- */
typedef struct { int year, month, day, hour, minute, weekday; /* 0 = Monday */ } ink_date;
ink_date ink_date_from(int64_t local_s);
int64_t ink_date_to(const ink_date *d); /* weekday ignored */
int32_t ink_day_number(int64_t local_s); /* days since 1970 */
const char *ink_weekday_name(int weekday);
const char *ink_month_name(int month); /* 1..12 */
int ink_days_in_month(int year, int month);

/* ---- settings ---- */
typedef struct {
    int text_size;     /* 0..3, reading face */
    int margins;       /* 0..2 */
    int justify;       /* 0/1 */
    int refresh_pages; /* full clean every N page turns; 0 = never */
    int sleep_min;     /* idle minutes before sleep; 0 = never */
    int goal_min;      /* daily reading goal; 0 = off */
    int scale_pct;     /* interface scale; 0 = from the panel's dpi */
    int clock24;
    int resume;        /* 1 = the reader was open when the device slept */
    char current[INK_PATH_MAX]; /* path of the current book, "" if none */
} ink_settings;

void ink_data_init(const char *data_dir);
const char *ink_data_dir(void);
/* Atomic replace of data_dir/name. `write` returns false to abort. */
bool ink_data_write(const char *name, bool (*write)(FILE *f, void *ctx), void *ctx);
FILE *ink_data_open(const char *name);

void ink_settings_load(ink_settings *s);
bool ink_settings_save(const ink_settings *s);

/* ---- reading statistics ---- */
#define INK_STATS_DAYS 42
typedef struct {
    int32_t day[INK_STATS_DAYS]; /* ascending day numbers, 0 = unused */
    uint32_t seconds[INK_STATS_DAYS];
    bool dirty;
} ink_stats;

void ink_stats_load(ink_stats *s);
bool ink_stats_save(ink_stats *s);
void ink_stats_add(ink_stats *s, int32_t day, uint32_t seconds);
int ink_stats_minutes(const ink_stats *s, int32_t day);
/* Consecutive days ending today (or yesterday) with at least min_minutes. */
int ink_stats_streak(const ink_stats *s, int32_t today, int min_minutes);

/* ---- per-book state ---- */
typedef struct {
    char title[96];
    char author[64];
    long offset; /* byte offset of the page being read, in the reading text */
    long size;   /* size of the reading text; 0 until first opened */
    int64_t last_s;
    int finished;
} ink_book_state;

uint32_t ink_path_hash(const char *path);
bool ink_book_state_load(const char *path, ink_book_state *st);
bool ink_book_state_save(const char *path, const ink_book_state *st);

/* ---- library ---- */
typedef enum { INK_BOOK_TXT, INK_BOOK_EPUB } ink_book_kind;
typedef struct {
    char path[INK_PATH_MAX];
    char title[96];
    char author[64];
    int64_t last_s;
    uint8_t kind;
    uint8_t percent;  /* 0..100 */
    uint8_t started;
    uint8_t finished;
} ink_book;

typedef struct {
    ink_book *books;
    int count, capacity;
} ink_library;

/* Scans books_dir and one level of folders below it. Started books come
 * first, most recent first; the rest follow by title. */
void ink_library_scan(ink_library *lib, const char *books_dir);
void ink_library_free(ink_library *lib);
bool ink_book_kind_of(const char *name, ink_book_kind *kind);
/* "Some_Book-title.epub" -> "Some Book-title". */
void ink_title_from_path(const char *path, char *out, size_t n);

#ifdef __cplusplus
}
#endif
#endif
