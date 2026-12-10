/**
 * @file lv_plane.h
 *
 */

#ifndef LV_PLANE_H
#define LV_PLANE_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "../core/lv_obj.h"

/**********************
 *      TYPEDEFS
 **********************/

LV_ATTRIBUTE_EXTERN_DATA extern const lv_obj_class_t lv_plane_class;

/**********************
 * GLOBAL PROTOTYPES
 **********************/

/**
 * Create a plane: a hardware window of the display controller. Its children are drawn into
 * the plane's own buffer, which the display controller blends over (or under) the rest of
 * the screen.
 * - Position: where the window is. Moving the plane doesn't redraw anything.
 * - Size: the size of the plane's buffer. Changing it reallocates the buffer.
 * - `opa` and `opa_layered`: the window's opacity, applied by the display controller.
 * - Children are clipped to the plane. Transforming the plane is ignored.
 * Without a free hardware plane, or if the driver rejects the plane's size or format, it is
 * drawn as a plain container.
 * @param parent    pointer to an object, it will be the parent of the new plane
 * @return          pointer to the new plane
 */
lv_obj_t * lv_plane_create(lv_obj_t * parent);

/**
 * Set the pixel format of the plane's buffer. Use a format with alpha for a plane below the
 * other content and for content that doesn't cover the whole plane.
 * Default: the display's color format.
 * @param obj   pointer to a plane
 * @param cf    the new color format
 * @return      LV_RESULT_INVALID if there's no hardware plane or the display controller
 *              can't blend `cf`: the format is unchanged
 */
lv_result_t lv_plane_set_color_format(lv_obj_t * obj, lv_color_format_t cf);

/**
 * Set the plane's order relative to the rest of the screen: negative = below it, positive =
 * above it. Planes on the same side are ordered by value. Default: 1.
 * The order isn't related to the object tree.
 * @param obj   pointer to a plane
 * @param zpos  the new order, not 0
 * @return      LV_RESULT_INVALID if there's no hardware plane or `zpos` is 0: the order is
 *              unchanged
 */
lv_result_t lv_plane_set_zpos(lv_obj_t * obj, int32_t zpos);

/**
 * @param obj   pointer to a plane
 * @return      the plane's color format
 */
lv_color_format_t lv_plane_get_color_format(const lv_obj_t * obj);

/**
 * @param obj   pointer to a plane
 * @return      the plane's order
 */
int32_t lv_plane_get_zpos(const lv_obj_t * obj);

/**
 * @param obj   pointer to a plane
 * @return      true if the plane is shown by a hardware plane, false if it is drawn as a
 *              plain container
 */
bool lv_plane_is_active(const lv_obj_t * obj);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_PLANE_H*/
