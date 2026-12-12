/**
 * @file lv_draw_eve.c
 *
 */

/*  Created on: 3 dic 2023
 *      Author: juanj
 *
 *  Modified by LVGL
 */

/*********************
 *      INCLUDES
 *********************/

#include "../../lvgl_public.h"
#if LV_USE_DRAW_EVE

#include "../../display/lv_display_private.h"
#include "lv_draw_eve_ram_g.h"
#include "lv_draw_eve.h"
#include "lv_eve.h"
#include "../lv_draw_buf_private.h"

/*********************
 *      DEFINES
 *********************/


/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/


static bool eve_takes(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_dsc_t * dsc);
static bool eve_can_draw_fill(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_fill_dsc_t * dsc);
static bool eve_can_draw_border(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_border_dsc_t * dsc);
static bool eve_can_draw_label(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_label_dsc_t * dsc);
static bool eve_can_draw_image(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_image_dsc_t * dsc);
static bool eve_can_draw_arc(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_arc_dsc_t * dsc);
static bool eve_can_draw_line(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_line_dsc_t * dsc);
static bool eve_can_draw_triangle(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_triangle_dsc_t * dsc);

static void disp_delete_cb(lv_event_t * e);

static lv_draw_buf_t * buf_alloc_no_memory(const lv_draw_buf_interface_t * ifc, uint32_t w, uint32_t h,
                                           lv_color_format_t cf);
static lv_result_t buf_map(const lv_draw_buf_interface_t * ifc, lv_draw_buf_t * buf, const lv_area_t * area,
                           lv_draw_buf_access_t access, lv_draw_buf_mapping_t * mapping);
static void buf_unmap(const lv_draw_buf_interface_t * ifc, lv_draw_buf_mapping_t * mapping);
static lv_result_t buf_reshape(const lv_draw_buf_interface_t * ifc, lv_draw_buf_t * buf, lv_color_format_t cf,
                               uint32_t w, uint32_t h, uint32_t stride);
static void buf_free(const lv_draw_buf_interface_t * ifc, lv_draw_buf_t * buf);

static void draw_line(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_area_t * clip_area,
                      const lv_draw_line_dsc_t * dsc);

/**********************
 *  GLOBAL PROTOTYPES
 **********************/

/**********************
 *  STATIC VARIABLES
 **********************/

static const lv_draw_unit_draw_cbs_t draw_cbs = {
    .draw_fill_cb = lv_draw_eve_fill,
    .can_draw_fill_cb = eve_can_draw_fill,
    .draw_border_cb = lv_draw_eve_border,
    .can_draw_border_cb = eve_can_draw_border,
    .draw_label_cb = lv_draw_eve_label,
    .can_draw_label_cb = eve_can_draw_label,
    .draw_image_cb = lv_draw_eve_image,
    .can_draw_image_cb = eve_can_draw_image,
    .draw_arc_cb = lv_draw_eve_arc,
    .can_draw_arc_cb = eve_can_draw_arc,
    .draw_line_cb = draw_line,
    .can_draw_line_cb = eve_can_draw_line,
    .draw_triangle_cb = lv_draw_eve_triangle,
    .can_draw_triangle_cb = eve_can_draw_triangle,
};

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void lv_draw_eve_init(void)
{
    lv_draw_eve_unit_t * draw_eve_unit = lv_draw_create_unit(sizeof(lv_draw_eve_unit_t));
    draw_eve_unit->base_unit.draw_cbs = &draw_cbs;
    /*EVE has no frame buffer that another unit could draw into*/
    draw_eve_unit->base_unit.fallback = NULL;

    /*The display and layers are drawn into EVE's display list, so their buffers hold no pixels.
     *Images and glyphs are CPU memory: EVE uploads them to RAM_G when it draws them.
     *EVE can't draw into CPU memory, so it can't import it*/
    draw_eve_unit->buf_ifc = (lv_draw_buf_interface_t) {
        .alloc_display_cb = buf_alloc_no_memory,
        .alloc_layer_cb = buf_alloc_no_memory,
        .alloc_image_cb = lv_draw_buf_cpu_alloc,
        .alloc_glyph_cb = lv_draw_buf_cpu_alloc,
        .free_cb = buf_free,
        .map_cb = buf_map,
        .unmap_cb = buf_unmap,
        .reshape_cb = buf_reshape,
        .ctx = draw_eve_unit,
    };
    draw_eve_unit->base_unit.buf_ifc = &draw_eve_unit->buf_ifc;

    lv_draw_eve_unit_g = draw_eve_unit;
}

void lv_draw_eve_set_display_data(lv_display_t * disp, const lv_draw_eve_parameters_t * params,
                                  lv_draw_eve_operation_cb_t op_cb)
{
    if(lv_draw_eve_unit_g == NULL) {
        LV_LOG_WARN("lv_draw_eve is not initialized.");
        return;
    }

    lv_draw_eve_unit_g->disp = disp;
    lv_draw_eve_unit_g->params = *params; /* make a copy */
    lv_draw_eve_unit_g->op_cb = op_cb;

    lv_display_add_event_cb(disp, disp_delete_cb, LV_EVENT_DELETE, NULL);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static bool eve_takes(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_dsc_t * dsc)
{
    LV_UNUSED(draw_unit);
    LV_UNUSED(layer);

    if(lv_draw_eve_unit_g == NULL || lv_draw_eve_unit_g->disp == NULL)
        return false;

    return dsc->user_data == NULL;
}

static bool eve_can_draw_fill(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_fill_dsc_t * dsc)
{
    return eve_takes(draw_unit, layer, &dsc->base);
}

static bool eve_can_draw_border(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_border_dsc_t * dsc)
{
    return eve_takes(draw_unit, layer, &dsc->base);
}

static bool eve_can_draw_label(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_label_dsc_t * dsc)
{
    return eve_takes(draw_unit, layer, &dsc->base);
}

static bool eve_can_draw_image(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_image_dsc_t * dsc)
{
    return eve_takes(draw_unit, layer, &dsc->base);
}

static bool eve_can_draw_arc(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_arc_dsc_t * dsc)
{
    return eve_takes(draw_unit, layer, &dsc->base);
}

static bool eve_can_draw_line(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_line_dsc_t * dsc)
{
    return eve_takes(draw_unit, layer, &dsc->base);
}

static bool eve_can_draw_triangle(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_draw_triangle_dsc_t * dsc)
{
    return eve_takes(draw_unit, layer, &dsc->base);
}

static void draw_line(lv_draw_unit_t * draw_unit, lv_layer_t * layer, const lv_area_t * clip_area,
                      const lv_draw_line_dsc_t * dsc)
{
    LV_UNUSED(draw_unit);
    lv_draw_line_iterate(layer, clip_area, dsc, lv_draw_eve_line, NULL);
}

static void disp_delete_cb(lv_event_t * e)
{
    lv_draw_eve_unit_g->disp = NULL;
    lv_draw_eve_unit_g = NULL;
}

static lv_draw_buf_t * buf_alloc_no_memory(const lv_draw_buf_interface_t * ifc, uint32_t w, uint32_t h,
                                           lv_color_format_t cf)
{
    lv_draw_buf_t * buf = lv_malloc_zeroed(sizeof(*buf));
    if(buf == NULL) return NULL;

    const uint32_t stride = lv_draw_buf_get_import_stride(ifc, w, cf);
    buf->header.magic = LV_DRAW_BUF_HEADER_MAGIC;
    buf->header.w = w;
    buf->header.h = h;
    buf->header.cf = cf;
    buf->header.stride = stride;
    buf->header.flags = LV_IMAGE_FLAGS_MODIFIABLE;
    return buf;
}

static lv_result_t buf_map(const lv_draw_buf_interface_t * ifc, lv_draw_buf_t * buf, const lv_area_t * area,
                           lv_draw_buf_access_t access, lv_draw_buf_mapping_t * mapping)
{
    /*The display list can't be read back, so buffers without memory can't be mapped*/
    if(!buf->is_cpu_buf) return LV_RESULT_INVALID;
    return lv_draw_buf_cpu_map(ifc, buf, area, access, mapping);
}

static void buf_unmap(const lv_draw_buf_interface_t * ifc, lv_draw_buf_mapping_t * mapping)
{
    LV_UNUSED(ifc);
    LV_UNUSED(mapping);
}

static lv_result_t buf_reshape(const lv_draw_buf_interface_t * ifc, lv_draw_buf_t * buf, lv_color_format_t cf,
                               uint32_t w, uint32_t h, uint32_t stride)
{
    LV_UNUSED(ifc);
    /*The display and layers hold no pixels, so any shape fits*/
    if(!buf->is_cpu_buf) return LV_RESULT_OK;
    const lv_draw_buf_cpu_t * cpu_buf = (const lv_draw_buf_cpu_t *)buf;
    return lv_draw_buf_calculate_size(w, h, cf, stride) <= cpu_buf->data_size ? LV_RESULT_OK : LV_RESULT_INVALID;
}

static void buf_free(const lv_draw_buf_interface_t * ifc, lv_draw_buf_t * buf)
{
    if(buf->is_cpu_buf) {
        lv_draw_buf_cpu_free(ifc, buf);
        return;
    }

    /*Poison the magic before freeing so UAF access can be detected*/
    buf->header.magic = LV_IMAGE_HEADER_DEADBEEF;
    lv_free(buf);
}


#endif /*LV_USE_DRAW_EVE*/
