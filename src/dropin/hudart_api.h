/* The new HUD art's drawing (hudart.c), for hud.c and the preview */
#ifndef HUDART_API_H
#define HUDART_API_H

struct art_item;
/* An item drawn: w x h palette indices (0 transparent), the item's origin (its 640 sprite's top
 * left) at ox, oy */
struct brr_art_bitmap { int w, h, ox, oy; uint8_t *pixels; };

const struct art_item *brr_art_sprite(int index);  /* a GAMEVGA.SPR sprite's, or NULL */
const struct art_item *brr_art_map(uint32_t key);  /* a level's map, by brr_art_hash of its 128x128 sprite */
uint32_t brr_art_hash(const uint8_t *p, size_t n);
/* The item at kx x ky picture pixels per 320 pixel (kept until brr_art_flush), or NULL */
const struct brr_art_bitmap *brr_art_draw(const struct art_item *item, int kx, int ky);
void brr_art_flush(void);
void brr_art_reserve(int n);  /* room for n more drawn, so none goes while a frame is composed */
int brr_art_count(int maps);
const struct art_item *brr_art_nth(int maps, int i);

#endif
