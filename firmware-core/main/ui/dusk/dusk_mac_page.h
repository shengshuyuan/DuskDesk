// [INPUT]: LVGL 顶层。
// [OUTPUT]: Mac电脑APP启动页的创建与销毁接口。
// [POS]: 6.2 寸页面路由与 Mac电脑APP启动页之间的接口。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#pragma once
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif
void dusk_mac_page_open(lv_obj_t *parent);
void dusk_mac_page_close(void);
#ifdef __cplusplus
}
#endif
