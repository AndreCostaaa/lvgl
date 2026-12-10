/**
 * @file lv_display_plane_private.h
 *
 */

#ifndef LV_DISPLAY_PLANE_PRIVATE_H
#define LV_DISPLAY_PLANE_PRIVATE_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "../lvgl_public.h"

/**********************
 *      TYPEDEFS
 **********************/

struct _lv_display_plane_t {
    lv_display_t * disp;
    lv_display_plane_t * next;

    lv_display_plane_config_t config;
    lv_display_plane_window_t window;

    /*Not used by the primary plane: it renders into the display's own buffers*/
    lv_draw_buf_t * buf_1;
    lv_draw_buf_t * buf_2;
    lv_draw_buf_t * buf_act;

    /*Invalid areas in display coordinates, inside `config.area`. Spike: a plane is always
     *redrawn whole, so this is only a dirty flag with the union kept for the flush.*/
    lv_area_t inv_area;
    bool inv;

    /*Objects whose subtree is drawn on this plane, in drawing order*/
    lv_obj_t ** roots;
    uint32_t root_count;

    void * driver_data;
    bool is_primary;
};

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Resolve the plane an object is drawn on.
 * @return  the plane, or NULL if the object is on the primary plane (or there are no planes)
 */
lv_display_plane_t * lv_display_plane_of_obj(const lv_obj_t * obj);

/**
 * Add an area to a non-primary plane's invalid area and request a refresh.
 */
void lv_display_plane_invalidate_area(lv_display_plane_t * plane, const lv_area_t * area);

/**
 * Remove a deleted object from its plane's roots.
 */
void lv_display_plane_remove_obj(lv_obj_t * obj);

/**
 * Render the invalid non-primary planes, flush them and commit everything staged.
 * Called by the refresh timer after the primary plane was rendered.
 * @param primary_flushed   true if the primary plane was flushed in this refresh
 */
void lv_display_plane_refr(lv_display_t * disp, bool primary_flushed);

/**
 * Free all planes of a display.
 */
void lv_display_plane_delete_all(lv_display_t * disp);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_DISPLAY_PLANE_PRIVATE_H*/
