// [INPUT]: 鱼缸计时器、逐行索引图集与昼夜色调。
// [OUTPUT]: 美人鱼往返巡游、独立于摆尾的双视角转头与两颗独立上浮的心形泡泡。
// [POS]: 鱼群前方的观赏层，不访问养成存档或投喂状态。
// [PROTOCOL]: Update this header on change, then check AGENTS.md
#include "aquarium_assets/mermaid.inc"

static const lv_image_dsc_t mer_heart = {
    .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_ARGB8888,
               .w = 24, .h = 24, .stride = 96},
    .data_size = sizeof(mer_bubble), .data = (const uint8_t *)mer_bubble
};

static void mer_unpack(uint32_t *dst, int frame, bool left) {
    const uint8_t *p = mer_rows + mer_offset[frame];
    const uint32_t *colors = mer_palette + 256 * frame;
    while (p[3]) {
        int start = p[0] + 256*p[1] + 65536*p[2];
        int count = p[3];
        p += 4;
        for (int i = start; i < start+count; i++) {
            int pos = left ? i + MER_W - 1 - 2*(i % MER_W) : i;
            dst[pos] = colors[*p++];
        }
    }
}

// 转到正面后再吐泡泡。回程较慢，头部和摆尾分开计时。
static int mer_head_pose(float turn) {
    if (turn < 0) return 0;
    float t = turn < .86f ? turn / .86f : (2.6f - turn) / .98f;
    t = aq_clampf(t, 0, 1);
    return (int)lroundf(MER_STEPS * t * t * (3 - 2*t));
}

static void mer_decode(mermaid_t *m, int frame) {
    int head = mer_head_pose(m->turn);
    if (frame == m->frame && head == m->head) return;
    uint32_t *dst = (uint32_t *)m->image.data;
    if (frame != m->frame) {
        memset(dst, 0, m->image.data_size);
        mer_unpack(dst, frame, m->left);
        mer_unpack(dst, MER_N, m->left);
    } else {
        // 只有视角改变时，清除上一帧脸部轮廓，保留肩背和尾鳍。
        int x = m->left ? MER_W-MER_RIGHT : MER_LEFT;
        for (int y = MER_TOP; y < MER_BOTTOM; y++) {
            memset(dst + y*MER_W + x, 0, (MER_RIGHT - MER_LEFT)*sizeof(*dst));
        }
    }
    mer_unpack(dst, MER_N + 1 + head, m->left);
    m->frame = frame;
    m->head = head;
    lv_obj_invalidate(m->body);
}

static void mer_init(aq_scene_t *s) {
    mermaid_t *m = &s->mermaid;
    aq_baked_frame_t fr = {0};
    if (!alloc_frame(&fr, MER_W, MER_H)) return;
    m->image = fr.dsc;
    m->body = lv_image_create(s->root);
    lv_obj_clear_flag(m->body, LV_OBJ_FLAG_CLICKABLE);
    m->frame = -1;
    m->x = -MER_W / 2;
    m->lane = 257;
    m->greet = true;
    m->turn = -1;
    mer_decode(m, 0);
    lv_image_set_src(m->body, &m->image);
    lv_obj_set_pos(m->body, -MER_W, 0);
    for (int i = 0; i < 2; i++) {
        m->heart[i] = lv_image_create(s->root);
        lv_image_set_src(m->heart[i], &mer_heart);
        lv_obj_clear_flag(m->heart[i], LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(m->heart[i], LV_OBJ_FLAG_HIDDEN);
    }
}

static void mer_bubbles(mermaid_t *m, float dt, float cy) {
    for (int i = 0; i < 2; i++) {
        lv_obj_t *img = m->heart[i];
        float birth = 0.89f + i * 0.54f;
        if (m->turn >= birth && m->turn - dt < birth) {
            m->bx[i] = m->x + (m->left ? -202 : 202);
            m->by[i] = cy - 39;
            m->life[i] = 2.45f;
            lv_obj_clear_flag(img, LV_OBJ_FLAG_HIDDEN);
        }
        if (m->life[i] <= 0) continue;
        m->life[i] -= dt;
        if (m->life[i] <= 0) {
            lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        float t = 2.45f - m->life[i];
        float drift = (m->left ? -1 : 1) * (29*t + 14*(1-expf(-6*t)) + 3*sinf(t*3+i));
        lv_obj_set_pos(img, lroundf(m->bx[i]+drift)-12, lroundf(m->by[i]-42*t)-12);
        lv_image_set_scale(img, (int)((i ? 266 : 344) * (1 - .78f*expf(-3*t))));
        lv_obj_set_style_image_opa(img, (int)(255*aq_clampf(m->life[i]*2,0,1)), 0);
    }
}

static void mer_step(aq_scene_t *s, float dt) {
    mermaid_t *m = &s->mermaid;
    if (!m->body) return;
    if (m->wait > 0) {
        m->wait -= dt;
        if (m->wait > 0) return;
        lv_obj_clear_flag(m->body, LV_OBJ_FLAG_HIDDEN);
    }
    // 仅在摆尾周期边界进入转头动作，首尾姿态连续。
    float period = m->turn >= 0 ? 2.6f : 1.7f;
    m->phase += dt / period;
    if (m->turn >= 0) m->turn += dt;
    if (m->phase >= 1) {
        m->phase -= 1;
        m->turn = -1;
        if (m->greet && (m->left ? AQ_W-m->x : m->x) > 458) {
            m->greet = false;
            m->turn = 0;
        }
    }
    float wave = cosf(AQ_TAU*m->phase);
    float speed = (74 + 6*wave) * (m->turn < 0 ? 1 : .56f+.44f*wave);
    m->x += dt * speed * (m->left ? -1 : 1);
    if (m->x > AQ_W+MER_W/2 || m->x < -MER_W/2) {
        m->left = !m->left;
        m->x = m->left ? AQ_W+MER_W/2 : -MER_W/2;
        m->wait = 12 + 12*aq_rand01(s);
        m->lane = 239 + 22*aq_rand01(s);
        m->greet = (++m->pass % 3 == 0);
        m->frame = -1;
        lv_obj_add_flag(m->body, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    float cy = m->lane + 13*sinf(m->x*.006f) + 3*sinf(AQ_TAU*m->phase);
    mer_decode(m, (int)(m->phase*MER_N));
    lv_obj_set_pos(m->body, lroundf(m->x)-MER_W/2, lroundf(cy)-MER_H/2);
    mer_bubbles(m, dt, cy);
}
