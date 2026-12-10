/**
 * @file lv_plane_private.h
 *
 */

#ifndef LV_PLANE_PRIVATE_H
#define LV_PLANE_PRIVATE_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/

#include "../../core/lv_obj_private.h"
#include "../../lvgl_public.h"

/**********************
 *      TYPEDEFS
 **********************/

/** Data of plane */
struct _lv_plane_t {
    lv_obj_t obj;
    lv_display_plane_t * plane;     /**< NULL: no hardware plane, drawn as a plain container*/
    lv_color_format_t cf;
    int32_t zpos;
};

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_PLANE_PRIVATE_H*/
