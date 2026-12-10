/**
 * @file lv_plane.c
 *
 */

/*********************
 *      INCLUDES
 *********************/

#include "lv_plane_private.h"
#include "../../core/lv_obj_class_private.h"
#include "../../display/lv_display_plane_private.h"

/*********************
 *      DEFINES
 *********************/
#define MY_CLASS (&lv_plane_class)

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void lv_plane_constructor(const lv_obj_class_t * class_p, lv_obj_t * obj);
static void lv_plane_destructor(const lv_obj_class_t * class_p, lv_obj_t * obj);
static lv_result_t reconfigure(lv_obj_t * obj, lv_color_format_t cf, int32_t zpos);

/**********************
 *  STATIC VARIABLES
 **********************/

const lv_obj_class_t lv_plane_class  = {
    .base_class = &lv_obj_class,
    .constructor_cb = lv_plane_constructor,
    .destructor_cb = lv_plane_destructor,
    .width_def = LV_SIZE_CONTENT,
    .height_def = LV_SIZE_CONTENT,
    .instance_size = sizeof(lv_plane_t),
    .name = "lv_plane",
};

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

lv_obj_t * lv_plane_create(lv_obj_t * parent)
{
    LV_LOG_INFO("begin");
    lv_obj_t * obj = lv_obj_class_create_obj(MY_CLASS, parent);
    lv_obj_class_init_obj(obj);
    return obj;
}

lv_result_t lv_plane_set_color_format(lv_obj_t * obj, lv_color_format_t cf)
{
    LV_CHECK_OBJ(obj, MY_CLASS, return LV_RESULT_INVALID);

    lv_plane_t * plane = (lv_plane_t *)obj;
    if(plane->cf == cf) return LV_RESULT_OK;
    if(reconfigure(obj, cf, plane->zpos) != LV_RESULT_OK) return LV_RESULT_INVALID;
    plane->cf = cf;
    return LV_RESULT_OK;
}

lv_result_t lv_plane_set_zpos(lv_obj_t * obj, int32_t zpos)
{
    LV_CHECK_OBJ(obj, MY_CLASS, return LV_RESULT_INVALID);

    lv_plane_t * plane = (lv_plane_t *)obj;
    if(zpos == 0) return LV_RESULT_INVALID;
    if(plane->zpos == zpos) return LV_RESULT_OK;
    if(reconfigure(obj, plane->cf, zpos) != LV_RESULT_OK) return LV_RESULT_INVALID;
    plane->zpos = zpos;
    return LV_RESULT_OK;
}

lv_color_format_t lv_plane_get_color_format(const lv_obj_t * obj)
{
    LV_CHECK_OBJ(obj, MY_CLASS, return LV_COLOR_FORMAT_UNKNOWN);
    return ((const lv_plane_t *)obj)->cf;
}

int32_t lv_plane_get_zpos(const lv_obj_t * obj)
{
    LV_CHECK_OBJ(obj, MY_CLASS, return 0);
    return ((const lv_plane_t *)obj)->zpos;
}

bool lv_plane_is_active(const lv_obj_t * obj)
{
    LV_CHECK_OBJ(obj, MY_CLASS, return false);
    const lv_plane_t * plane = (const lv_plane_t *)obj;
    return plane->plane && plane->plane->active;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void lv_plane_constructor(const lv_obj_class_t * class_p, lv_obj_t * obj)
{
    LV_UNUSED(class_p);
    LV_TRACE_OBJ_CREATE("begin");

    lv_plane_t * plane = (lv_plane_t *)obj;
    lv_display_t * disp = lv_obj_get_display(obj);
    plane->cf = lv_display_get_color_format(disp);
    plane->zpos = 1;
    plane->plane = lv_display_plane_create(disp, obj);
    if(plane->plane == NULL) LV_LOG_WARN("no hardware plane, drawn as a plain container");

    lv_obj_set_scrollable(obj, false);

    LV_TRACE_OBJ_CREATE("finished");
}

static void lv_plane_destructor(const lv_obj_class_t * class_p, lv_obj_t * obj)
{
    LV_UNUSED(class_p);
    lv_plane_t * plane = (lv_plane_t *)obj;
    lv_display_plane_delete(plane->plane);
    plane->plane = NULL;
}

static lv_result_t reconfigure(lv_obj_t * obj, lv_color_format_t cf, int32_t zpos)
{
    lv_plane_t * plane = (lv_plane_t *)obj;
    if(plane->plane == NULL) return LV_RESULT_INVALID;

    /*Without a size yet the driver can't check it: checked at the first refresh with a size*/
    lv_obj_update_layout(obj);
    if(lv_obj_get_width(obj) <= 0 || lv_obj_get_height(obj) <= 0) return LV_RESULT_OK;

    return lv_display_plane_configure(plane->plane, cf, zpos);
}
