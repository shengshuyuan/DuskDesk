#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# [INPUT]: 鱼缸服务与模拟存档。
# [OUTPUT]: 验证水景独立性、余粮、成长与存档兼容。
# [POS]: 鱼缸服务宿主机回归测试。
# [PROTOCOL]: Update this header on change, then check AGENTS.md

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
AQUA_C = ROOT / "main/services/aquarium/dusk_aquarium.c"
AQUA_INC = ROOT / "main/services/aquarium"

HARNESS = r"""
#undef NDEBUG
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DUSK_AQUARIUM_TEST 1
#include "dusk_aquarium.c"

static aquarium_save_t mock_flash;
static bool mock_has_data = false;
static bool mock_write_ok = true;
static uint32_t mock_today = 20261211;

static bool read_record(aquarium_save_t *record) {
    if (mock_has_data) *record = mock_flash;
    return true;
}

static bool write_record(const aquarium_save_t *record) {
    if (!mock_write_ok) return false;
    mock_flash = *record;
    mock_has_data = true;
    return true;
}

static uint32_t local_day(void) { return mock_today; }

static void reboot_sim(void) {
    loaded = false;
    memset(&saved, 0, sizeof(saved));
}

int main(void) {
    // 初始状态有 4 条鱼、3 次投喂额度和 7 个鱼种，水声默认关闭。
    for (uint8_t k = 0; k < DUSK_AQUARIUM_KINDS; ++k) {
        assert(strlen(dusk_aquarium_kind_name(k)) > 0);
    }
    assert(strlen(dusk_aquarium_kind_name(DUSK_AQUARIUM_KINDS)) == 0);

    const dusk_aquarium_state_t *st = dusk_aquarium_state();
    assert(st->count == 4);
    assert(st->remaining == 3);
    assert(st->sound == 0);
    assert(dusk_aquarium_christmas());
    const aquarium_save_t initial = saved;
    assert(dusk_aquarium_set_christmas(false));
    assert(!dusk_aquarium_christmas());
    assert(dusk_aquarium_set_christmas(true));
    assert(!memcmp(&initial, &saved, sizeof(saved)));
    assert(st->fish[0].adult == 1 && st->fish[2].adult == 0 && st->fish[2].growth == 0);

    // 三次投喂分别消耗一次额度。第四次不增加成长。
    for (int i = 1; i <= 3; ++i) {
        assert(dusk_aquarium_feed());
        assert(dusk_aquarium_state()->remaining == 3 - i);
        assert(dusk_aquarium_state()->fish[2].growth == i * 4);
    }
    assert(!dusk_aquarium_feed());
    assert(dusk_aquarium_state()->fish[2].growth == 12);

    // 3. 重启后保留进度，跨日刷新余粮；幼鱼喂满成长值后变大。
    reboot_sim();
    assert(dusk_aquarium_state()->remaining == 0);
    assert(dusk_aquarium_state()->fish[2].growth == 12);

    ++mock_today;
    assert(dusk_aquarium_state()->remaining == 3);
    for (int i = 0; i < 3; ++i) assert(dusk_aquarium_feed());
    assert(dusk_aquarium_state()->fish[2].growth == DUSK_AQUARIUM_GROWTH);
    assert(dusk_aquarium_state()->fish[2].adult == 1);

    // 4. 水声开关持久化与写入失败保护。
    assert(dusk_aquarium_set_sound(true));
    assert(dusk_aquarium_state()->sound == 1);
    mock_write_ok = false;
    assert(!dusk_aquarium_set_sound(false));
    assert(dusk_aquarium_state()->sound == 1);
    mock_write_ok = true;

    // 5. 选鱼最多 8 条，超额拒绝，非法品种拒绝。
    assert(!dusk_aquarium_add(DUSK_AQUARIUM_KINDS, false));
    while (dusk_aquarium_state()->count < DUSK_AQUARIUM_CAPACITY) {
        assert(dusk_aquarium_add(1, false));
    }
    assert(dusk_aquarium_state()->count == DUSK_AQUARIUM_CAPACITY);
    assert(!dusk_aquarium_add(0, true));

    // 6. 断电重启校验全部持久化字段。
    reboot_sim();
    st = dusk_aquarium_state();
    assert(st->count == DUSK_AQUARIUM_CAPACITY);
    assert(st->sound == 1);
    assert(st->fish[2].adult == 1);

    // 旧档剩 0、1、2 次时各增加一次。保存失败可重试，重启后额度不重复增加。
    aquarium_save_t legacy = mock_flash;
    legacy.version = 1;
    for (uint8_t remaining = 0; remaining <= 2; ++remaining) {
        mock_flash = legacy;
        mock_flash.tank.remaining = remaining;
        reboot_sim();
        st = dusk_aquarium_state();
        assert(st->remaining == remaining + 1);
        assert(st->count == legacy.tank.count && st->sound == legacy.tank.sound);
        assert(memcmp(st->fish, legacy.tank.fish, sizeof(st->fish)) == 0);
        mock_write_ok = false;
        assert(!dusk_aquarium_feed());
        assert(st->remaining == remaining + 1);
        assert(mock_flash.version == 1);
        mock_write_ok = true;
        assert(dusk_aquarium_feed());
        reboot_sim();
        assert(dusk_aquarium_state()->remaining == remaining);
        assert(mock_flash.version == SAVE_VERSION);
    }
    mock_flash = legacy;
    mock_flash.tank.remaining = 0;
    ++mock_today;
    reboot_sim();
    assert(dusk_aquarium_state()->remaining == 3);

    printf("dusk_aquarium_test ok\n");
    return 0;
}
"""


def main() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "test.c"
        exe = Path(tmp) / "test"
        src.write_text(HARNESS, encoding="utf-8")
        subprocess.run(
            ["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", f"-I{AQUA_INC}", str(src), "-o", str(exe)],
            check=True,
        )
        res = subprocess.run([str(exe)], check=True, text=True, capture_output=True)
        print(res.stdout.strip())


if __name__ == "__main__":
    main()
