// -*- coding: utf-8 -*-
// [INPUT]: LVGL 父容器、关闭回调、鱼缸状态服务与水声接口。
// [OUTPUT]: 创建 1280x452 互动鱼缸场景并切换静置隐藏/点亮操作模式。
// [POS]: 桌面入口与静置息屏共用的鱼缸主场景，由 dusk_idle.c 持有生命周期。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*dusk_aquarium_close_cb_t)(void);

lv_obj_t *dusk_aquarium_scene_create(lv_obj_t *parent, dusk_aquarium_close_cb_t close_cb);
void dusk_aquarium_scene_set_immersive(lv_obj_t *scene, bool immersive);

#ifdef __cplusplus
}
#endif
