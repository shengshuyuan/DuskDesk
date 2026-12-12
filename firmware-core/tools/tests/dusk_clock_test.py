"""核对固件使用的 POSIX 时区把已知时刻显示成北京时间。"""
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
header = root / "main/services/time"
out = root / ".cache/dusk-clock-test"
out.mkdir(parents=True, exist_ok=True)
program = out / "dusk_clock_test.c"
program.write_text(r'''
#define _POSIX_C_SOURCE 200809L
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "dusk_clock.h"

int main(void) {
    assert(setenv("TZ", DUSK_CLOCK_TZ, 1) == 0);
    tzset();
    const time_t sample = 1765348200;
    struct tm local_time;
    assert(localtime_r(&sample, &local_time) != NULL);
    assert(local_time.tm_hour == 14);
    assert(local_time.tm_min == 30);
    assert(strcmp(DUSK_CLOCK_NTP, "ntp.aliyun.com") == 0);
    puts("dusk_clock_test ok");
    return 0;
}
''', encoding="utf-8")
binary = out / "dusk_clock_test"
compile = subprocess.run(
    ["cc", "-std=c11", "-Wall", "-Werror", "-I", str(header), str(program), "-o", str(binary)],
    check=False, text=True, capture_output=True)
if compile.returncode != 0:
    raise SystemExit(compile.stderr)
run = subprocess.run([str(binary)], check=False, text=True, capture_output=True)
if run.returncode != 0:
    raise SystemExit(run.stdout + run.stderr)
print(run.stdout.strip())
