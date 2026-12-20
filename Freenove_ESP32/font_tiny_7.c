/*
 * font_tiny_7: Montserrat Medium, 7 px, only the characters L O C U T (the "LOC" / "UTC" label on the logo dial), 4 bpp.
 * Generated with lv_font_conv from the Montserrat font files of the @fontsource/montserrat package.
 * Montserrat is Copyright 2011 The Montserrat Project Authors (https://github.com/JulietaUla/Montserrat),
 * licensed under the SIL Open Font License, Version 1.1 (https://openfontlicense.org).
 */
/*******************************************************************************
 * Size: 7 px
 * Bpp: 4
 * Opts: --font fs/package/files/montserrat-latin-500-normal.woff --size 7 --bpp 4 --symbols LOCUT --format lvgl --lv-include lvgl.h --lv-font-name font_tiny_7 --no-compress -o font_tiny_7.c
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl.h"
#endif

#ifndef FONT_TINY_7
#define FONT_TINY_7 1
#endif

#if FONT_TINY_7

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0043 "C" */
    0x8, 0xaa, 0x56, 0x60, 0x0, 0x91, 0x0, 0x6,
    0x60, 0x1, 0x8, 0xaa, 0x50,

    /* U+004C "L" */
    0x47, 0x0, 0x4, 0x70, 0x0, 0x47, 0x0, 0x4,
    0x70, 0x0, 0x4c, 0xaa, 0x0,

    /* U+004F "O" */
    0x8, 0xaa, 0x70, 0x66, 0x0, 0x84, 0x91, 0x0,
    0x37, 0x66, 0x0, 0x84, 0x8, 0xaa, 0x70,

    /* U+0054 "T" */
    0xac, 0xca, 0x0, 0x46, 0x0, 0x4, 0x60, 0x0,
    0x46, 0x0, 0x4, 0x60, 0x0,

    /* U+0055 "U" */
    0x56, 0x0, 0xb5, 0x60, 0xb, 0x46, 0x0, 0xb3,
    0x80, 0xa, 0x9, 0xab, 0x30
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 80, .box_w = 5, .box_h = 5, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 13, .adv_w = 67, .box_w = 5, .box_h = 5, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 26, .adv_w = 94, .box_w = 6, .box_h = 5, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 41, .adv_w = 66, .box_w = 5, .box_h = 5, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 54, .adv_w = 89, .box_w = 5, .box_h = 5, .ofs_x = 0, .ofs_y = 0}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/

static const uint16_t unicode_list_0[] = {
    0x0, 0x9, 0xc, 0x11, 0x12
};

/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 67, .range_length = 19, .glyph_id_start = 1,
        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL, .list_length = 5, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 4,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif
};



/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t font_tiny_7 = {
#else
lv_font_t font_tiny_7 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 5,          /*The maximum line height required by the font*/
    .base_line = 0,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = -1,
    .underline_thickness = 0,
#endif
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = NULL,
#endif
    .user_data = NULL,
};



#endif /*#if FONT_TINY_7*/

