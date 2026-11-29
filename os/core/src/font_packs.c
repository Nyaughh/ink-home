/* Links the font packs chosen at configure time into read-only data.
 * INK_FONT_DIR is the absolute path of os/core/fonts; each INK_PACK_<scale>_<bpp>
 * definition includes one pack. */
#include "ink/font.h"

#ifdef __APPLE__
#define INK_INCBIN(sym, file) \
    __asm__(".const_data\n.balign 4\n.globl _" #sym "\n_" #sym ":\n.incbin \"" file "\"\n" \
            ".globl _" #sym "_end\n_" #sym "_end:\n.text\n"); \
    extern const uint8_t sym[], sym##_end[]
#else
#define INK_INCBIN(sym, file) \
    __asm__(".pushsection .rodata\n.balign 4\n.global " #sym "\n" #sym ":\n.incbin \"" file "\"\n" \
            ".global " #sym "_end\n" #sym "_end:\n.popsection\n"); \
    extern const uint8_t sym[], sym##_end[]
#endif

#ifdef INK_PACK_75_1
INK_INCBIN(ink_pack_75_1, INK_FONT_DIR "/folio-75-1.inkfont");
#endif
#ifdef INK_PACK_100_1
INK_INCBIN(ink_pack_100_1, INK_FONT_DIR "/folio-100-1.inkfont");
#endif
#ifdef INK_PACK_150_1
INK_INCBIN(ink_pack_150_1, INK_FONT_DIR "/folio-150-1.inkfont");
#endif
#ifdef INK_PACK_150_2
INK_INCBIN(ink_pack_150_2, INK_FONT_DIR "/folio-150-2.inkfont");
#endif
#ifdef INK_PACK_200_2
INK_INCBIN(ink_pack_200_2, INK_FONT_DIR "/folio-200-2.inkfont");
#endif

static ink_pack packs[5];
static int pack_count = -1;

static void add(const uint8_t *start, const uint8_t *end) {
    if (ink_pack_open(&packs[pack_count], start, (size_t)(end - start))) pack_count++;
}

static void load(void) {
    if (pack_count >= 0) return;
    pack_count = 0;
#ifdef INK_PACK_75_1
    add(ink_pack_75_1, ink_pack_75_1_end);
#endif
#ifdef INK_PACK_100_1
    add(ink_pack_100_1, ink_pack_100_1_end);
#endif
#ifdef INK_PACK_150_1
    add(ink_pack_150_1, ink_pack_150_1_end);
#endif
#ifdef INK_PACK_150_2
    add(ink_pack_150_2, ink_pack_150_2_end);
#endif
#ifdef INK_PACK_200_2
    add(ink_pack_200_2, ink_pack_200_2_end);
#endif
    (void)add;
}

int ink_packs_builtin(const ink_pack **out) {
    load();
    if (out) *out = packs;
    return pack_count;
}

const ink_pack *ink_packs_pick(int scale_pct, int bpp) {
    load();
    const ink_pack *best = NULL;
    for (int i = 0; i < pack_count; i++) {
        const ink_pack *p = &packs[i];
        if (!best) { best = p; continue; }
        bool fits = p->scale_pct <= scale_pct, best_fits = best->scale_pct <= scale_pct;
        if (fits != best_fits) { if (fits) best = p; continue; }
        if (p->scale_pct != best->scale_pct) {
            /* Among fitting packs take the largest; among oversized, the smallest. */
            if ((p->scale_pct > best->scale_pct) == fits) best = p;
        } else if (p->bpp == bpp) {
            best = p;
        }
    }
    return best;
}
