// -*- coding: utf-8 -*-
// [INPUT]: aq_scene_t 场景状态、PSRAM 预烘焙多帧图集与单帧步长 dt。
// [OUTPUT]: 按游程变化的成鱼透视与缸友运动。无饲料时跳过粒子扫描。每次投放 32 粒，给两只蟹和田螺各留两粒沉底。
// [POS]: 由 dusk_aquarium_scene.c 包含的拟真动物实体与运动学模块，鱼与乌龟层级位于时钟之上、美人鱼下方。
// [PROTOCOL]: Update this header on change, then check AGENTS.md

// 7 种淡水鱼的日常巡航参数（有快有慢：甩尾短冲 + 水阻慢滑；喂食时迅速提速）。
static const fish_profile_t k_fish_profiles[DUSK_AQUARIUM_KINDS] = {
    {32.0f, 0.50f, 1.50f, 78.0f, 316.0f},   // 琉金：优雅舒展、甩尾短冲
    {28.0f, 0.55f, 1.70f, 90.0f, 322.0f},   // 兰寿：圆背轻摇
    {31.0f, 0.45f, 1.40f, 78.0f, 312.0f},   // 鹤顶红：长尾滑行
    {30.0f, 0.48f, 1.45f, 86.0f, 320.0f},   // 黑龙睛：从容缓游
    {27.0f, 0.55f, 1.75f, 96.0f, 324.0f},   // 珍珠鳞：短摆轻浮
    {46.0f, 0.45f, 2.05f, 76.0f, 306.0f},   // 朱文金：流线长距巡航
    {50.0f, 0.58f, 2.45f, 72.0f, 218.0f},   // 孔雀鱼：上层灵动短冲
};

static void place_frame_1to1(lv_obj_t *img, const lv_image_dsc_t *dsc, float cx, float cy,
                             int32_t *lx, int32_t *ly, const lv_image_dsc_t **lsrc) {
    if (!img || !dsc) return;
    if (*lsrc != dsc) {
        lv_image_set_src(img, dsc);
        *lsrc = dsc;
    }
    const int32_t px = (int32_t)lroundf(cx - (float)dsc->header.w * 0.5f);
    const int32_t py = (int32_t)lroundf(cy - (float)dsc->header.h * 0.5f);
    if (px != *lx || py != *ly) {
        lv_obj_set_pos(img, px, py);
        *lx = px;
        *ly = py;
    }
}

static void apply_creature_night_tint(lv_obj_t *img, bool night) {
    if (!img) return;
    lv_obj_set_style_image_recolor(img, lv_color_hex(0x030E2Au), 0);
    lv_obj_set_style_image_recolor_opa(img, night ? 112 : 0, 0);
}

static const lv_image_dsc_t *fish_frame_dsc(uint8_t kind, bool adult, int8_t dir, int frame_idx) {
    if (kind >= DUSK_AQUARIUM_KINDS) kind = 0;
    const aq_fish_bank_t *bank = &s_atlas.fish[kind][adult ? 1 : 0];
    const int d = (dir < 0) ? 1 : 0;
    if (frame_idx < 0 || frame_idx >= AQ_FISH_TOTAL_FRAMES) frame_idx = 0;
    if (bank->baked && bank->frames[d][frame_idx].buf) return &bank->frames[d][frame_idx].dsc;
    return &s_aqua_fish_dsc[kind];
}

static bool has_active_food(const aq_scene_t *s) {
    for (int i = 0; i < AQ_SHARED_PELLETS; ++i) {
        if (s->pellets[i].active) return true;
    }
    return false;
}

// 以近处为基准。圆身成鱼游到远处时，视距再增加约 6%。
static int fish_scale(const fish_actor_t *f, float depth) {
    if (!f->adult) return LV_SCALE_NONE;
    static const float near_scale[DUSK_AQUARIUM_KINDS] = {
        0.94f, 0.97f, 0.97f, 0.97f, 0.97f, 0, 0
    };
    float base = near_scale[f->kind];
    return base ? (int)lroundf(LV_SCALE_NONE * base / (1 + .064f * depth)) : LV_SCALE_NONE;
}

static void sync_fish_depth(aq_scene_t *s) {
    // 只改变绘制顺序。保持存档、投喂目标和鱼群数组的顺序。
    fish_actor_t *order[DUSK_AQUARIUM_CAPACITY];
    float depths[DUSK_AQUARIUM_CAPACITY];
    for (int i = 0; i < s->fish_count; i++) {
        fish_actor_t *f = &s->fish[i];
        float depth = .5f - .5f * cosf(f->depth_phase);
        lv_image_set_scale(f->img, fish_scale(f, depth));
        int j = i;
        while (j > 0 && depths[j-1] < depth) {
            depths[j] = depths[j-1];
            order[j] = order[j-1];
            j--;
        }
        depths[j] = depth;
        order[j] = f;
    }
    lv_obj_t *above = s->mermaid.body ? s->mermaid.body : s->btn_back;
    int first = lv_obj_get_index(above) - s->fish_count;
    for (int i = 0; i < s->fish_count; i++) {
        if (lv_obj_get_index(order[i]->img) != first+i)
            lv_obj_move_to_index(order[i]->img, first+i);
    }
}

static void init_fish_actor(aq_scene_t *s, int idx, const dusk_aquarium_fish_t *data, bool fresh_spawn) {
    static const float init_x[DUSK_AQUARIUM_CAPACITY] = {410, 810, 560, 955, 490, 870, 350, 710};
    static const float init_y[DUSK_AQUARIUM_CAPACITY] = {188, 250, 128, 166, 265, 138, 134, 218};
    static const int8_t init_dir[DUSK_AQUARIUM_CAPACITY] = {1, -1, 1, -1, 1, -1, 1, -1};

    aq_ensure_fish_bank(data->kind, data->adult != 0);

    fish_actor_t *f = &s->fish[idx];
    if (!f->img) {
        f->img = lv_image_create(s->root);
        lv_obj_clear_flag(f->img, LV_OBJ_FLAG_CLICKABLE);
    }
    f->kind = data->kind;
    f->growth = data->growth;
    f->adult = data->adult != 0;
    f->dir = init_dir[idx % DUSK_AQUARIUM_CAPACITY];
    f->heading = f->dir;
    f->turn = 0.0f;
    f->last_turn = -5.0f;
    f->x = fresh_spawn ? 640.0f : init_x[idx % DUSK_AQUARIUM_CAPACITY];
    f->y = fresh_spawn ? 205.0f : init_y[idx % DUSK_AQUARIUM_CAPACITY];
    f->vx = (float)f->dir * 22.0f;
    f->vy = 0.0f;
    f->tx = aq_clampf(f->x + (float)f->dir * 220.0f, 180.0f, 1100.0f);
    f->ty = f->y;
    f->phase = (float)idx * 1.35f;
    f->burst_phase = (float)idx * 1.9f;
    f->depth_phase = (float)idx * 2.4f;
    f->next_turn = s->age + 2.5f + (float)idx * 0.8f;
    f->pause_until = 0.0f;
    f->last_x = f->last_y = -9999;
    f->last_src = NULL;

    apply_creature_night_tint(f->img, !s->daytime);
    place_frame_1to1(f->img, fish_frame_dsc(f->kind, f->adult, f->dir, 0),
                     f->x, f->y, &f->last_x, &f->last_y, &f->last_src);
    // 鱼始终在时钟之上、操作按钮之下，可从时钟前优雅游过。
    lv_obj_t *above = s->mermaid.body ? s->mermaid.body : s->btn_back;
    if (above) lv_obj_move_to_index(f->img, lv_obj_get_index(above));
}

static void sync_fish_from_state(aq_scene_t *s, bool fresh_last) {
    const dusk_aquarium_state_t *st = dusk_aquarium_state();
    for (int i = 0; i < st->count; ++i) {
        aq_ensure_fish_bank(st->fish[i].kind, st->fish[i].adult != 0);
        if (i >= s->fish_count) {
            init_fish_actor(s, i, &st->fish[i], fresh_last && i == st->count - 1);
        } else {
            s->fish[i].kind = st->fish[i].kind;
            s->fish[i].growth = st->fish[i].growth;
            s->fish[i].adult = st->fish[i].adult != 0;
        }
    }
    s->fish_count = st->count;
    sync_fish_depth(s);
}

static void init_mates(aq_scene_t *s) {
    aq_ensure_mates_baked();
    const struct {
        uint8_t kind;
        float x, y;
        float min_x, max_x, min_y, max_y;
        int8_t dir;
    } specs[AQ_MATES] = {
        {MATE_TURTLE, 290.0f, 392.0f, 175.0f, 1105.0f, 386.0f, 404.0f,  1},
        {MATE_SHRIMP, 268.0f, 344.0f, 130.0f,  620.0f, 265.0f, 392.0f,  1},
        {MATE_SHRIMP, 986.0f, 344.0f, 660.0f, 1150.0f, 265.0f, 392.0f, -1},
        [AQ_BOTTOM_MATE_FIRST] =
        {MATE_CRAB,   368.0f, 412.0f, 130.0f,  610.0f, 404.0f, 418.0f,  1},
        {MATE_CRAB,   916.0f, 414.0f, 670.0f, 1150.0f, 406.0f, 420.0f, -1},
        {MATE_SNAIL,  156.0f, 416.0f, 110.0f,  380.0f, 408.0f, 422.0f,  1},
    };

    for (int i = 0; i < AQ_MATES; ++i) {
        mate_actor_t *m = &s->mates[i];
        m->kind = specs[i].kind;
        m->x = specs[i].x;
        m->y = specs[i].y;
        m->min_x = specs[i].min_x;
        m->max_x = specs[i].max_x;
        m->min_y = specs[i].min_y;
        m->max_y = specs[i].max_y;
        m->dir = specs[i].dir;
        m->heading = m->dir;
        m->tx = aq_clampf(m->x + (float)m->dir * 120.0f, m->min_x, m->max_x);
        m->ty = m->y;
        m->phase = (float)i * 1.1f;
        m->next_turn = 2.0f + (float)i * 1.2f;
        m->state_timer = (m->kind == MATE_TURTLE) ? (18.0f + aq_rand01(s) * 10.0f)
                       : (m->kind == MATE_SHRIMP) ? (3.5f + aq_rand01(s) * 4.5f)
                       : 0.0f;
        m->mode = 0;
        m->last_x = m->last_y = -9999;
        m->last_src = NULL;
        m->img = lv_image_create(s->root);
        lv_obj_clear_flag(m->img, LV_OBJ_FLAG_CLICKABLE);
        apply_creature_night_tint(m->img, !s->daytime);

        const int d = (m->dir < 0) ? 1 : 0;
        const lv_image_dsc_t *init_dsc =
            (m->kind == MATE_TURTLE) ? &s_atlas.turtle[d][0][0].dsc :
            (m->kind == MATE_CRAB)   ? &s_atlas.crab[0].dsc :
            (m->kind == MATE_SHRIMP) ? &s_atlas.shrimp[d][0].dsc :
                                       &s_atlas.snail[d][0].dsc;
        place_frame_1to1(m->img, init_dsc, m->x, m->y, &m->last_x, &m->last_y, &m->last_src);
    }
}

static void init_bubbles(aq_scene_t *s) {
    aq_ensure_mates_baked();
    static const float cols[2] = {205.0f, 1012.0f};
    const int night = s->daytime ? 0 : 1;
    for (int i = 0; i < AQ_BUBBLES; ++i) {
        bubble_t *b = &s->bubbles[i];
        b->ephemeral = (i >= AQ_BUBBLES - 2);
        b->active = !b->ephemeral;
        b->size_idx = (uint8_t)(i & 1);
        b->base_x = cols[i % 2] + (aq_rand01(s) - 0.5f) * 14.0f;
        b->y = 66.0f + aq_rand01(s) * 265.0f;
        b->vy = 20.0f + aq_rand01(s) * 12.0f;
        b->phase = aq_rand01(s) * AQ_TAU;
        b->x = b->base_x + sinf(b->y / 26.0f + b->phase) * 6.0f;

        b->dot = lv_image_create(s->root);
        lv_obj_clear_flag(b->dot, LV_OBJ_FLAG_CLICKABLE);
        lv_image_set_src(b->dot, &s_atlas.bubble[night][b->size_idx].dsc);
        lv_obj_set_pos(b->dot, (int32_t)lroundf(b->x - 4.0f), (int32_t)lroundf(b->y - 4.0f));
        if (!b->active) lv_obj_add_flag(b->dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static void init_pellets(aq_scene_t *s) {
    for (int i = 0; i < AQ_PELLETS; ++i) {
        pellet_t *p = &s->pellets[i];
        p->dot = lv_obj_create(s->root);
        lv_obj_remove_style_all(p->dot);
        lv_obj_clear_flag(p->dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        const int d = (i % 2 == 0) ? 7 : 6;
        lv_obj_set_size(p->dot, d, d);
        lv_obj_set_style_radius(p->dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(p->dot, lv_color_hex(AQ_COL_PELLET_FILL), 0);
        lv_obj_set_style_bg_opa(p->dot, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(p->dot, lv_color_hex(AQ_COL_PELLET_RIM), 0);
        lv_obj_set_style_border_opa(p->dot, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(p->dot, 1, 0);
        lv_obj_add_flag(p->dot, LV_OBJ_FLAG_HIDDEN);
        p->active = false;
    }
}

static void spawn_pellets(aq_scene_t *s, float tap_x) {
    s->pellets_active = true;
    const float cx = aq_clampf(tap_x, 220.0f, 1060.0f);
    for (int i = 0; i < AQ_PELLETS; ++i) {
        pellet_t *p = &s->pellets[i];
        p->x = aq_clampf(cx + (aq_rand01(s) - 0.5f) * 160.0f, 180.0f, 1100.0f);
        p->y = 50.0f + aq_rand01(s) * 20.0f;
        p->vy = 24.0f + aq_rand01(s) * 16.0f;
        p->drift = (aq_rand01(s) - 0.5f) * 9.0f;
        p->delay = (float)i * 0.045f + aq_rand01(s) * 0.06f;
        p->bottom_until = 0.0f;
        if (i >= AQ_SHARED_PELLETS) {
            const int n = i - AQ_SHARED_PELLETS;
            const mate_actor_t *m = &s->mates[AQ_BOTTOM_MATE_FIRST + n / AQ_PELLETS_PER_BOTTOM_MATE];
            const float dx = (n % AQ_PELLETS_PER_BOTTOM_MATE == 0) ? -12.0f : 12.0f;
            p->x = aq_clampf(m->x + dx, m->min_x, m->max_x);
            p->vy += 28.0f;
        }
        p->active = true;
        lv_obj_set_pos(p->dot, (int32_t)lroundf(p->x - 3.0f), (int32_t)lroundf(p->y - 3.0f));
        lv_obj_clear_flag(p->dot, LV_OBJ_FLAG_HIDDEN);
    }
}

static pellet_t *nearest_pellet(aq_scene_t *s, float x, float y, float min_y, float max_y) {
    pellet_t *best = NULL;
    float best_d2 = 1e9f;
    for (int i = 0; i < AQ_SHARED_PELLETS; ++i) {
        pellet_t *p = &s->pellets[i];
        if (!p->active || p->delay > 0.0f) continue;
        if (p->y < min_y || p->y > max_y) continue;
        float dx = p->x - x;
        float dy = p->y - y;
        float d2 = dx * dx + dy * dy;
        if (d2 < best_d2) {
            best_d2 = d2;
            best = p;
        }
    }
    return best;
}

static pellet_t *bottom_food(aq_scene_t *s, int mate_index) {
    // 每只底栖缸友持有相邻的固定槽位。其他缸友只搜索水层槽位。
    int first = AQ_SHARED_PELLETS + (mate_index - AQ_BOTTOM_MATE_FIRST) * AQ_PELLETS_PER_BOTTOM_MATE;
    for (int i = first; i < first + AQ_PELLETS_PER_BOTTOM_MATE; ++i) {
        pellet_t *p = &s->pellets[i];
        if (p->active && p->bottom_until > s->age) return p;
    }
    return NULL;
}

static void hide_pellet(pellet_t *p) {
    p->active = false;
    lv_obj_add_flag(p->dot, LV_OBJ_FLAG_HIDDEN);
}

static void step_bubbles(aq_scene_t *s, float dt) {
    for (int i = 0; i < AQ_BUBBLES; ++i) {
        bubble_t *b = &s->bubbles[i];
        if (!b->active) continue;
        b->y -= b->vy * dt;
        if (b->y < 52.0f) {
            if (b->ephemeral) {
                b->active = false;
                lv_obj_add_flag(b->dot, LV_OBJ_FLAG_HIDDEN);
                continue;
            }
            b->y = 335.0f + aq_rand01(s) * 28.0f;
        }
        b->x = b->base_x + sinf(b->y / 26.0f + b->phase) * 6.0f;
        lv_obj_set_pos(b->dot, (int32_t)lroundf(b->x - 4.0f), (int32_t)lroundf(b->y - 4.0f));
    }
}

static void step_pellets(aq_scene_t *s, float dt) {
    s->pellets_active = false;
    for (int i = 0; i < AQ_PELLETS; ++i) {
        pellet_t *p = &s->pellets[i];
        if (!p->active) continue;
        s->pellets_active = true;
        if (p->delay > 0.0f) {
            p->delay -= dt;
            continue;
        }
        if (p->bottom_until > 0.0f) {
            if (s->age >= p->bottom_until) hide_pellet(p);
            continue;
        }
        p->y += p->vy * dt;
        p->x += (p->drift + sinf(s->age * 2.4f + (float)i) * 5.0f) * dt;
        p->drift *= (1.0f - fminf(1.0f, dt * 1.4f));
        if (p->y >= 404.0f) {
            p->y = 404.0f;
            if (i >= AQ_SHARED_PELLETS) {
                p->bottom_until = s->age + 20.0f;
            } else {
                p->vy *= 0.85f;
                if (p->vy < 1.5f) {
                    hide_pellet(p);
                    continue;
                }
            }
        }
        lv_obj_set_pos(p->dot, (int32_t)lroundf(p->x - 3.0f), (int32_t)lroundf(p->y - 3.0f));
    }
}

static void step_fish(aq_scene_t *s, float dt, bool feeding) {
    const bool lively = feeding || (s->age < s->active_until);

    for (int i = 0; i < s->fish_count; ++i) {
        fish_actor_t *f = &s->fish[i];
        const fish_profile_t *prof = &k_fish_profiles[f->kind < DUSK_AQUARIUM_KINDS ? f->kind : 0];
        pellet_t *food = feeding ? nearest_pellet(s, f->x, f->y, 48.0f, 365.0f) : NULL;

        if (food) {
            f->tx = aq_clampf(food->x, 180.0f, 1100.0f);
            f->ty = aq_clampf(food->y, 70.0f, 328.0f);
            f->pause_until = 0.0f;
        } else if (s->age >= f->next_turn) {
            int8_t ahead = (aq_rand01(s) < 0.74f) ? f->dir : (int8_t)-f->dir;
            float reach = 180.0f + aq_rand01(s) * 320.0f;
            float tx = f->x + (float)ahead * reach;
            if (tx < 190.0f || tx > 1090.0f) tx = f->x - (float)ahead * reach;
            f->tx = aq_clampf(tx, 190.0f, 1090.0f);
            f->ty = aq_clampf(f->y + (aq_rand01(s) - 0.5f) * 130.0f, prof->y_min, prof->y_max);
            f->pause_until = (aq_rand01(s) < (lively ? 0.14f : 0.34f))
                ? s->age + 0.8f + aq_rand01(s) * 1.6f
                : 0.0f;
            f->next_turn = s->age + (lively ? 3.0f : 4.5f) + aq_rand01(s) * 4.8f;
        }

        float dx = f->tx - f->x;
        float dy = f->ty - f->y;
        float dist = hypotf(dx, dy);

        // 流畅的快慢交替：甩尾轻冲 + 顺滑慢漂；投喂时显著提速抢食。
        f->burst_phase = fmodf(f->burst_phase + dt * (food ? 5.2f : 2.1f), AQ_TAU);
        float pulse = fmaxf(0.0f, sinf(f->burst_phase));
        float burst = 0.65f + prof->burst_amp * (pulse * pulse * 1.35f);
        float adult_factor = f->adult ? 0.94f : 1.12f;
        float speed;
        if (food) {
            speed = prof->cruise * 2.45f;
        } else if (s->age < f->pause_until) {
            speed = 4.0f;
        } else {
            float pace = lively ? 1.25f : 1.0f;
            speed = prof->cruise * adult_factor * pace * burst * fminf(1.0f, dist / 65.0f);
        }

        float wx = (dist > 4.0f) ? (dx / dist) * speed : 0.0f;
        float wy = (dist > 4.0f) ? aq_clampf((dy / dist) * speed, -speed * 0.48f, speed * 0.48f) : 0.0f;

        for (int j = 0; j < s->fish_count; ++j) {
            if (j == i) continue;
            float ox = (f->x - s->fish[j].x) / 96.0f;
            float oy = (f->y - s->fish[j].y) / 56.0f;
            float e = hypotf(ox, oy);
            if (e > 0.001f && e < 1.35f) {
                float push = (1.35f - e) / 1.35f * (food ? 12.0f : 24.0f);
                wx += (ox / e) * push;
                wy += (oy / e) * push * 0.7f;
            }
        }
        if (f->x < 200.0f) wx += (200.0f - f->x) * 0.85f;
        else if (f->x > 1080.0f) wx -= (f->x - 1080.0f) * 0.85f;

        int8_t want_dir = (fabsf(wx) > 6.0f) ? (wx > 0.0f ? 1 : -1) : f->dir;
        if (f->turn <= 0.0f && want_dir != f->dir && (food || s->age - f->last_turn > 1.2f)) {
            f->heading = want_dir;
            f->turn = AQ_FISH_TURN_SEC;
            f->last_turn = s->age;
        }
        bool banking_turn = false;
        float turn_arc_y = 0.0f;
        if (f->turn > 0.0f) {
            f->turn = fmaxf(0.0f, f->turn - dt);
            if (f->turn <= AQ_FISH_TURN_SEC * 0.5f) f->dir = f->heading;
            const float u = 1.0f - (f->turn / AQ_FISH_TURN_SEC);
            banking_turn = (u >= 0.15f && u <= 0.85f);
            turn_arc_y = sinf(u * 3.1415926f) * 3.5f;
            wx *= 0.45f;
        }

        f->vx += (wx - f->vx) * fminf(1.0f, dt * 3.2f);
        f->vy += (wy - f->vy) * fminf(1.0f, dt * 3.0f);
        f->x = aq_clampf(f->x + f->vx * dt, 180.0f, 1100.0f);
        float hover_bob = sinf(s->age * 2.0f + (float)i * 1.4f) * (s->age < f->pause_until ? 3.5f : 1.8f);
        f->y = aq_clampf(f->y + (f->vy + hover_bob) * dt, 66.0f, 332.0f);

        float spd = hypotf(f->vx, f->vy);
        // 按游动距离推进，静止时不缩放，快速抢食时限制变化速度。
        f->depth_phase = fmodf(f->depth_phase + dt * fminf(spd, 38.0f) * AQ_TAU / 780, AQ_TAU);
        float hz = fminf(4.4f, prof->tail_hz * (0.55f + spd / 34.0f));
        f->phase = fmodf(f->phase + dt * AQ_TAU * hz, AQ_TAU);

        if (food && hypotf(food->x - f->x, food->y - f->y) < 34.0f) {
            hide_pellet(food);
            f->pause_until = s->age + 0.30f;
        }

        int frame_idx = banking_turn
            ? AQ_FISH_TURN_FRAME
            : ((int)floorf((f->phase / AQ_TAU) * (float)AQ_FISH_SWIM_FRAMES) % AQ_FISH_SWIM_FRAMES);
        place_frame_1to1(f->img, fish_frame_dsc(f->kind, f->adult, f->dir, frame_idx),
                         f->x, f->y + turn_arc_y, &f->last_x, &f->last_y, &f->last_src);
    }
    sync_fish_depth(s);
}

static void step_turtle(aq_scene_t *s, mate_actor_t *m, pellet_t *food, float dt, bool feeding) {

    if (m->mode == TURTLE_CRAWL) {
        if (!feeding && s->age >= m->state_timer) {
            m->mode = TURTLE_ASCEND;
            float side = (m->x < 640.0f) ? 1.0f : -1.0f;
            m->tx = aq_clampf(m->x + side * (160.0f + aq_rand01(s) * 110.0f), m->min_x + 50.0f, m->max_x - 50.0f);
            m->ty = 60.0f;
            m->pause_until = 0.0f;
        } else if (food && food->y >= 310.0f) {
            m->tx = aq_clampf(food->x, m->min_x, m->max_x);
            m->ty = m->min_y + (m->max_y - m->min_y) * 0.5f;
            m->pause_until = 0.0f;
        } else if (s->age >= m->next_turn) {
            m->tx = m->min_x + aq_rand01(s) * (m->max_x - m->min_x);
            m->ty = m->min_y + aq_rand01(s) * (m->max_y - m->min_y);
            m->pause_until = s->age + 2.2f + aq_rand01(s) * 3.5f;
            m->next_turn = m->pause_until + 7.5f + aq_rand01(s) * 8.0f;
        }
    } else if (m->mode == TURTLE_ASCEND) {
        if (hypotf(m->tx - m->x, m->ty - m->y) < 16.0f || m->y <= 62.0f) {
            m->mode = TURTLE_BREATHE;
            m->pause_until = s->age + 8.5f + aq_rand01(s) * 5.0f;
            m->dart_cooldown = s->age + 4.0f;
        }
    } else if (m->mode == TURTLE_BREATHE) {
        if (s->age >= m->dart_cooldown && m->dart_cooldown > 0.0f) {
            emit_breath_bubble(s, m->x + (float)m->dir * 28.0f, m->y - 6.0f);
            m->dart_cooldown = 0.0f;
        }
        if (feeding || s->age >= m->pause_until) {
            emit_breath_bubble(s, m->x + (float)m->dir * 28.0f, m->y - 6.0f);
            m->mode = TURTLE_DIVE;
            float side = (m->x < 640.0f) ? 1.0f : -1.0f;
            m->tx = aq_clampf(m->x + side * (150.0f + aq_rand01(s) * 110.0f), m->min_x, m->max_x);
            m->ty = m->min_y + aq_rand01(s) * (m->max_y - m->min_y);
        }
    } else {
        if (m->y >= m->min_y - 3.0f) {
            m->mode = TURTLE_CRAWL;
            m->state_timer = s->age + 24.0f + aq_rand01(s) * 16.0f;
            m->pause_until = s->age + 2.0f;
            m->next_turn = s->age + 7.0f + aq_rand01(s) * 6.0f;
        }
    }

    float dx = m->tx - m->x;
    float dy = m->ty - m->y;
    float dist = hypotf(dx, dy);
    float wx = 0.0f, wy = 0.0f;
    float bob = 0.0f;
    int pose_mode = 0;

    if (m->mode == TURTLE_CRAWL) {
        bool moving = s->age >= m->pause_until && dist > 5.0f;
        if (moving) {
            m->phase = fmodf(m->phase + dt * (food ? 7.5f : 4.4f), AQ_TAU);
            float push = 0.35f + 0.85f * fmaxf(0.0f, sinf(m->phase));
            float spd = (food ? 30.0f : 15.0f) * push;
            wx = (dx / dist) * spd;
            wy = (dy / dist) * spd * 0.45f;
            bob = -fmaxf(0.0f, sinf(m->phase)) * 1.6f;
        }
    } else if (m->mode == TURTLE_ASCEND || m->mode == TURTLE_DIVE) {
        pose_mode = (m->mode == TURTLE_ASCEND) ? 1 : 2;
        m->phase = fmodf(m->phase + dt * (feeding ? 7.8f : 6.0f), AQ_TAU);
        float stroke = 0.50f + 0.60f * (0.5f + 0.5f * sinf(m->phase));
        float base = (m->mode == TURTLE_ASCEND) ? 32.0f : (feeding ? 42.0f : 30.0f);
        float spd = base * stroke * fminf(1.0f, dist / 24.0f);
        if (dist > 4.0f) {
            wx = (dx / dist) * spd;
            wy = (dy / dist) * spd;
        }
    } else {
        pose_mode = 1;
        m->phase = fmodf(m->phase + dt * 1.8f, AQ_TAU);
        bob = sinf(m->phase) * 2.8f;
    }

    if (fabsf(wx) > 2.0f && m->mode != TURTLE_BREATHE) m->dir = (wx > 0.0f) ? 1 : -1;
    m->vx += (wx - m->vx) * fminf(1.0f, dt * 3.4f);
    m->vy += (wy - m->vy) * fminf(1.0f, dt * 3.4f);
    m->x = aq_clampf(m->x + m->vx * dt, m->min_x, m->max_x);
    float y_lo = (m->mode == TURTLE_CRAWL) ? m->min_y : 58.0f;
    m->y = aq_clampf(m->y + m->vy * dt, y_lo, m->max_y);

    if (food && hypotf(food->x - m->x, food->y - m->y) < 34.0f) {
        hide_pellet(food);
    }

    const int d = (m->dir < 0) ? 1 : 0;
    const bool active_legs = (m->mode != TURTLE_CRAWL) || (fabsf(m->vx) > 1.8f);
    const int k = active_legs ? ((int)floorf((m->phase / AQ_TAU) * (float)AQ_TURTLE_FRAMES) % AQ_TURTLE_FRAMES) : 0;
    place_frame_1to1(m->img, &s_atlas.turtle[d][pose_mode][k].dsc,
                     m->x, m->y + bob, &m->last_x, &m->last_y, &m->last_src);
}

static void step_shrimp(aq_scene_t *s, mate_actor_t *m, pellet_t *food, float dt) {
    if (m->mode != SHRIMP_DART && s->age >= m->dart_cooldown) {
        for (int i = 0; i < s->fish_count; ++i) {
            if (hypotf(s->fish[i].x - m->x, s->fish[i].y - m->y) < 66.0f) {
                m->mode = SHRIMP_DART;
                m->state_timer = s->age + 0.28f;
                m->dart_cooldown = s->age + 6.5f + aq_rand01(s) * 4.5f;
                m->vx = (float)(-m->dir) * 88.0f;
                m->vy = -32.0f;
                break;
            }
        }
    }

    float wx = 0.0f, wy = 0.0f;
    if (m->mode == SHRIMP_DART) {
        m->vx *= (1.0f - fminf(1.0f, dt * 2.8f));
        m->vy += 56.0f * dt;
        m->x = aq_clampf(m->x + m->vx * dt, m->min_x, m->max_x);
        m->y = aq_clampf(m->y + m->vy * dt, m->min_y - 20.0f, m->max_y);
        m->phase = fmodf(m->phase + dt * AQ_TAU * 5.0f, AQ_TAU);
        if (s->age >= m->state_timer) {
            m->mode = SHRIMP_GRAZE;
            m->pause_until = s->age + 1.0f;
            m->next_turn = s->age + 3.0f;
        }
    } else {
        if (food && food->x >= m->min_x - 60.0f && food->x <= m->max_x + 60.0f) {
            m->mode = SHRIMP_SWIM;
            m->tx = aq_clampf(food->x, m->min_x, m->max_x);
            m->ty = aq_clampf(food->y, m->min_y, m->max_y);
            m->pause_until = 0.0f;
        } else if (s->age >= m->next_turn) {
            m->mode = (aq_rand01(s) < 0.38f) ? SHRIMP_SWIM : SHRIMP_GRAZE;
            m->tx = m->min_x + aq_rand01(s) * (m->max_x - m->min_x);
            m->ty = (m->mode == SHRIMP_SWIM)
                ? (m->min_y + aq_rand01(s) * (m->max_y - m->min_y) * 0.72f)
                : (m->max_y - aq_rand01(s) * 32.0f);
            m->pause_until = s->age + (m->mode == SHRIMP_GRAZE ? (1.2f + aq_rand01(s) * 2.0f) : 0.35f);
            m->next_turn = m->pause_until + 3.5f + aq_rand01(s) * 4.5f;
        }

        float dx = m->tx - m->x;
        float dy = m->ty - m->y;
        float dist = hypotf(dx, dy);
        if (s->age >= m->pause_until && dist > 3.0f) {
            float spd = (m->mode == SHRIMP_SWIM)
                ? (food ? 52.0f : 26.0f) * fminf(1.0f, dist / 28.0f)
                : 11.0f;
            wx = (dx / dist) * spd;
            wy = (dy / dist) * spd * (m->mode == SHRIMP_SWIM ? 0.75f : 0.45f);
        }
        if (fabsf(wx) > 1.8f) m->dir = (wx > 0.0f) ? 1 : -1;
        m->vx += (wx - m->vx) * fminf(1.0f, dt * 4.2f);
        m->vy += (wy - m->vy) * fminf(1.0f, dt * 4.2f);
        m->x = aq_clampf(m->x + m->vx * dt, m->min_x, m->max_x);
        m->y = aq_clampf(m->y + m->vy * dt, m->min_y, m->max_y);
        float hz = food ? 4.4f : (m->mode == SHRIMP_SWIM ? 2.8f : (fabsf(m->vx) > 1.8f ? 2.0f : 0.9f));
        m->phase = fmodf(m->phase + dt * AQ_TAU * hz, AQ_TAU);
    }

    if (food && hypotf(food->x - m->x, food->y - m->y) < 30.0f) {
        hide_pellet(food);
    }

    const int d = (m->dir < 0) ? 1 : 0;
    const int k = (int)floorf((m->phase / AQ_TAU) * (float)AQ_SHRIMP_FRAMES) % AQ_SHRIMP_FRAMES;
    place_frame_1to1(m->img, &s_atlas.shrimp[d][k].dsc,
                     m->x, m->y, &m->last_x, &m->last_y, &m->last_src);
}

static void step_crab(aq_scene_t *s, mate_actor_t *m, pellet_t *food, float dt) {
    if (food && food->x >= m->min_x - 60.0f && food->x <= m->max_x + 60.0f && food->y >= 330.0f) {
        m->tx = aq_clampf(food->x, m->min_x, m->max_x);
        m->pause_until = 0.0f;
    } else if (s->age >= m->next_turn) {
        float delta = (aq_rand01(s) < 0.5f ? -1.0f : 1.0f) * (60.0f + aq_rand01(s) * 120.0f);
        float tx = m->x + delta;
        if (tx < m->min_x || tx > m->max_x) tx = m->x - delta;
        m->tx = aq_clampf(tx, m->min_x, m->max_x);
        m->pause_until = s->age + 2.2f + aq_rand01(s) * 2.8f;
        m->next_turn = m->pause_until + 3.0f + aq_rand01(s) * 3.2f;
    }

    float dx = m->tx - m->x;
    bool moving = s->age >= m->pause_until && fabsf(dx) > 3.0f;
    float target_vx = moving ? ((dx > 0.0f ? 1.0f : -1.0f) * (food ? 46.0f : 25.0f)) : 0.0f;
    m->vx += (target_vx - m->vx) * fminf(1.0f, dt * 8.0f);
    float nx = aq_clampf(m->x + m->vx * dt, m->min_x, m->max_x);
    m->stride += fabsf(nx - m->x);
    m->x = nx;
    m->y = m->min_y + (m->max_y - m->min_y) * 0.5f + sinf(m->x / 42.0f) * 2.5f;

    if (food && hypotf(food->x - m->x, food->y - m->y) < 30.0f) {
        hide_pellet(food);
        m->pause_until = s->age + 1.2f;
    }

    const int k = (fabsf(m->vx) > 2.0f) ? ((int)floorf(m->stride / 4.5f) % AQ_CRAB_FRAMES) : 0;
    place_frame_1to1(m->img, &s_atlas.crab[k].dsc,
                     m->x, m->y, &m->last_x, &m->last_y, &m->last_src);
}

static void step_snail(aq_scene_t *s, mate_actor_t *m, pellet_t *food, float dt) {
    if (food) {
        m->tx = aq_clampf(food->x, m->min_x, m->max_x);
        m->pause_until = 0.0f;
    } else if (s->age >= m->next_turn) {
        m->tx = m->min_x + aq_rand01(s) * (m->max_x - m->min_x);
        m->pause_until = s->age + 4.5f + aq_rand01(s) * 5.0f;
        m->next_turn = m->pause_until + 12.0f + aq_rand01(s) * 10.0f;
    }

    float dx = m->tx - m->x;
    bool moving = s->age >= m->pause_until && fabsf(dx) > 2.5f;
    float target_vx = moving ? ((dx > 0.0f ? 1.0f : -1.0f) * 3.2f) : 0.0f;
    m->vx += (target_vx - m->vx) * fminf(1.0f, dt * 1.6f);
    if (fabsf(m->vx) > 0.6f) m->dir = (m->vx > 0.0f) ? 1 : -1;

    m->x = aq_clampf(m->x + m->vx * dt, m->min_x, m->max_x);
    float rock_u = (m->x - m->min_x) / (m->max_x - m->min_x);
    m->y = m->max_y - sinf(rock_u * 3.1415926f) * 8.0f;
    m->phase = fmodf(m->phase + dt * 1.6f, AQ_TAU);
    if (food && hypotf(food->x - m->x, food->y - m->y) < 23.0f) {
        hide_pellet(food);
    }

    const int d = (m->dir < 0) ? 1 : 0;
    const int k = (int)floorf((m->phase / AQ_TAU) * (float)AQ_SNAIL_FRAMES) % AQ_SNAIL_FRAMES;
    place_frame_1to1(m->img, &s_atlas.snail[d][k].dsc,
                     m->x, m->y, &m->last_x, &m->last_y, &m->last_src);
}

static void step_mates(aq_scene_t *s, float dt, bool feeding) {
    for (int i = 0; i < AQ_MATES; ++i) {
        mate_actor_t *m = &s->mates[i];
        pellet_t *food = s->pellets_active && i >= AQ_BOTTOM_MATE_FIRST ? bottom_food(s, i) : NULL;
        if (feeding && !food && m->kind != MATE_SNAIL) {
            food = nearest_pellet(s, m->x, m->y, m->min_y - 110.0f, 410.0f);
        }
        if (m->kind == MATE_TURTLE) step_turtle(s, m, food, dt, feeding);
        else if (m->kind == MATE_SHRIMP) step_shrimp(s, m, food, dt);
        else if (m->kind == MATE_CRAB) step_crab(s, m, food, dt);
        else step_snail(s, m, food, dt);
    }
}
