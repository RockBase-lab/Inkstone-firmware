# NM-EPD-420-4C API Reference (Phase 2)

All endpoints are prefixed with `/api/v1` and, unless noted, require
`Authorization: Bearer <token>`. The token is generated randomly on first
boot (32 hex chars) and shown on the AP-mode page and in the serial log;
`POST /api/v1/token` rotates it (requires the old token).

**Open mode (no token, for home use)**: after
`POST /api/v1/auth {"open": true}`, all `/api/v1/*` calls skip auth.
NVS-persisted, off by default. Directly toggleable in AP mode (anyone on the
hotspot can already see the token); in STA mode a valid token is required to
change it, so nobody on the LAN can silently disable auth. Fine for trusted
home networks; keep it off if the device may join untrusted networks.

**mDNS access**: after provisioning, the device answers at `inkstone.local`,
so users do not need to look up its IP. Only one device using this fixed
hostname should be active on a LAN.

For **NM-EPD-420-6C**, use `frame_format: "ssd2693-4bpp"` and `frame_bytes: 60000`
from `/status` or `/api/v1/status`. A raw frame is 400×300, row-major,
two pixels per byte (even column in the high nibble). The codes are black `0`,
white `1`, yellow `2`, red `3`, blue `5`, green `6`. JPEG/PNG support
`default` (six-color Floyd–Steinberg) or `none`; `retro` is 4C-only.
After HTTP 202, wait for `busy` to become false, then check `refresh_failed`.
The examples below use the 4C frame format unless stated otherwise.

## POST /api/v1/display — main endpoint

| Content-Type | body | handling |
|---|---|---|
| `application/octet-stream` | 30000B raw 2bpp | written straight to the panel (fastest, recommended) |
| `image/jpeg` | JPEG bytes | on-device decode → 4:3 center-crop → scale to 400×300 → quantize by `profile` |
| `image/png` | PNG bytes | same as JPEG |

### Query parameters

| Query | Values | Default | Meaning |
|---|---|---|---|
| `profile` | `default` / `retro` / `none` | `default` | Quantization profile. `default` = luma-weighted Floyd–Steinberg. `retro` = OKLab matching against a panel-calibrated warm palette, with hue-aware candidate masking (cool hues are dithered with black+white only) and a stylised tone curve. `none` = nearest colour, no dithering. |
| `dither` | `on` / `off` | `on` | Legacy alias. `off` is equivalent to `profile=none`. `profile` wins when both are given. |

An unrecognised `profile` value returns **400**, not a silent fallback. With
`application/octet-stream` the `profile` parameter is ignored: the body is
already a packed frame, so it is written as-is.

`retro` holds roughly 1.9 MB of PSRAM (work + mask + error buffers) versus the
`default` path's error buffers alone. If allocation fails it answers **422**
with `"hint":"retro requires more PSRAM"`.

### Choosing between them

Neither profile is strictly better; they differ in what they optimise.

| | `default` | `retro` |
|---|---|---|
| Goal | fidelity | stylised, film-like grain |
| Cool regions (sky, water) | dithers into red speckle | masked to black+white only |
| Highlights / shadows | can crush to pure white / black | lifted and compressed |
| Good for | warm-toned subjects, general use | images with large cool areas |

For an interactive side-by-side comparison, use the upload page — it renders both
and lets the user pick. Both profiles are byte-identical across the firmware, the
browser and `tools/convert_image.py`; see `docs/RETRO.md`.

The upload page also offers exposure, saturation, contrast and a three-point
Tone Curve before the two quantizers. The curve adjusts luminance with fixed
black/white endpoints; moving a control point replaces RETRO's built-in tone
curve in the browser to avoid stacking two tone curves. Neutral settings keep
the original quantizer output. It sends the resulting packed raw frame; these adjustments
are browser-only and do not affect JPEG/PNG uploads to this API or scheduled
JPEG/PNG pull. The existing cross-port parity guarantee applies to the same
RGB888 input to each quantizer; matching adjusted images across clients would
also require the same preprocessing parameters and implementation on each port.

| code | meaning |
|---|---|
| 202 | accepted, async refresh (~30 s) |
| 400 | bad length/format, or unknown `profile` |
| 401 | missing/wrong token |
| 409 | refresh in progress, body carries `retry_after_s` |
| 415 | unsupported Content-Type |
| 422 | decode/quantize failed |
| 429 | min refresh interval not met, carries `Retry-After` header |

## GET /api/v1/status

```json
{"busy":false,"last_update":1726..., "battery_mv":3902,"ip":"192.168.1.66",
 "ssid":"Home","mode":"sta","sleep_in_s":241,"min_interval_s":60,
 "idle_timeout_s":300,"post_refresh_grace_s":120,"sched_wake_s":0,"batt_low_mv":3400,
 "next_allowed_update":1726...,"stay_awake":false,"boot_count":7,
 "auth_open":false,"profiles":["default","retro","none"]}
```

`profiles` lists the quantization profiles this build accepts, so a caller can
discover capability rather than probe for it.

## GET /api/v1/pull and POST /api/v1/pull

Both require the device Bearer token (unless open mode is enabled). `GET`
returns the saved pull source, quantization profile and timer interval:

```json
{"url":"http://192.168.1.20/frame.jpg","profile":"retro","interval_s":3600}
```

`POST` accepts a JSON object with required `url` and optional `profile`
(`default`, `retro`, `none`) and `interval_s`. A new URL defaults to 3600 s
if the timer was disabled; `"url":""` disables scheduled pull. The interval
must be at least the current minimum refresh interval and at most 604800 s.
These settings are persisted in NVS. Timer wakes use STA only: if Wi-Fi or
the fetch fails, the old image stays visible and the device sleeps again.
Button wakes and cold boots still enter the normal web/API service window.

The first implementation accepts **HTTP only**, intended for a trusted LAN;
HTTPS requires certificate validation and is not yet supported. The URL is
limited to 256 characters. Redirects and chunked/unknown-length responses
are rejected. Respond with `200`, a `Content-Length` no greater than 2 MiB,
and `Content-Type: application/octet-stream` (exactly 30000 bytes of fixed
2bpp panel codes), `image/jpeg`, or `image/png`. Raw data bypasses the
profile; JPEG/PNG use the same on-device quantizers as `/api/v1/display`.
An identical frame skips the panel refresh. Pull does not expose a web server
during the scheduled wake; there is no HA push or ETag/304 support yet.

## POST /api/v1/sleep

- `{"delay_s": N}` — enter deep sleep N seconds from now; `0` sleeps as soon
   as any refresh already in progress finishes
- `{"stay_awake": true|false}` — stay-awake mode (kept in RTC, survives reboot)
- Set one or more persisted parameters: `{"idle_timeout_s":300,
   "post_refresh_grace_s":120,"min_refresh_interval_s":60,"sched_wake_s":0,
   "batt_low_mv":3400}`. `min_refresh_interval_s` cannot be lowered below the
   firmware safety floor. The response returns all effective values.

## POST /api/v1/token — rotate token, returns `{"token":"..."}`

## POST /api/v1/auth — open mode toggle

`{"open": true|false}`: once open, `/api/v1/*` skips Bearer auth (home
simplification). Callable without a token in AP mode; requires a token in STA
mode. `auth_open` in `/api/v1/status` and `/setup-info` reflects the state.

## Constraints for AI callers (plan section 6.4)

1. The device may be in deep sleep: probe with `GET /api/v1/status` first;
   **no response within 3 s means it is asleep** — ask the user to press the
   BOOT key, or wait for a scheduled wake window.
2. After a refresh the device stays awake for `POST_REFRESH_GRACE_S`
   (default 120 s) and may then sleep; never assume it stays online.
3. For always-on desktop use (USB powered), call
   `POST /api/v1/sleep {"stay_awake":true}` first.
4. Minimal call example: `tools/push_image.py`.

## Pixel format cheat sheet (plan section 3)

2 bits/px: 0=black 1=white 2=yellow 3=red; 4 pixels per byte, MSB first;
row-major; full frame 400×300/4 = 30000 bytes. Reference implementation:
`tools/convert_image.py`.

**The wire codes are fixed across profiles.** RETRO uses red=2/yellow=3 only
inside its matching palette; it swaps those indices to the panel codes before
packing. The RGB values below are for quantization/preview, not wire colors:

| wire code | panel color | `default` matching RGB | `retro` matching RGB |
|---|---|---|---|
| 0 | black | (0,0,0) | (35,31,32) |
| 1 | white | (255,255,255) | (233,231,222) |
| 2 | yellow | (255,210,0) | (229,197,79) |
| 3 | red | (200,30,30) | (193,80,62) |

Raw frames carry no profile marker. A decoder always interprets wire codes by
panel color; a preview may choose a profile-specific RGB palette separately.

---

# NM-EPD-420-4C API 文档（Phase 2）

前缀 `/api/v1`，除标注外均需 `Authorization: Bearer <token>`。
token 首次启动随机生成（32 位 hex），显示在 AP 模式页面与串口日志；
`POST /api/v1/token` 可轮换（需旧 token）。

**开放模式（免 token，家用简化）**：`POST /api/v1/auth {"open": true}` 后，
`/api/v1/*` 全部免鉴权，NVS 持久化，默认关闭。AP 模式下可直接切换（同热点访客本就能看到 token）；STA 模式下必须持 token 才能改，防止局域网内他人偷偷放开鉴权。
家用可信网络可开；设备会暴露到不可信网络时请保持关闭。

**mDNS 访问**：配网后设备地址为 `inkstone.local`，无需查询 IP；同一局域网内只应有一台设备使用该固定名称。

**NM-EPD-420-6C**：从 `/status` 或 `/api/v1/status` 获取 `frame_format: "ssd2693-4bpp"` 和 `frame_bytes: 60000`。原始帧为 400×300、逐行排列，每字节两个像素，偶数列在高半字节；黑 `0`、白 `1`、黄 `2`、红 `3`、蓝 `5`、绿 `6`。JPEG/PNG 支持 `default`（六色 Floyd–Steinberg）和 `none`，不支持 `retro`。收到 HTTP 202 后，等待 `busy` 变为 `false`，再检查 `refresh_failed`。下文示例默认使用四色帧格式。

## POST /api/v1/display — 主接口

| Content-Type | body | 处理 |
|---|---|---|
| `application/octet-stream` | 30000B raw 2bpp | 直写面板（最快，推荐） |
| `image/jpeg` | JPEG 字节流 | 设备端解码 → 裁剪 4:3 → 缩放 400×300 → 按 `profile` 量化 |
| `image/png` | PNG 字节流 | 同上 |

### 查询参数

| 参数 | 取值 | 默认 | 说明 |
|---|---|---|---|
| `profile` | `default` / `retro` / `none` | `default` | 量化方案。`default` = 亮度加权 Floyd–Steinberg；`retro` = OKLab 匹配面板校准暖色盘，附带色相感知候选掩码（冷色相只用黑白抖动）与风格化影调曲线；`none` = 最近色，不抖动。 |
| `dither` | `on` / `off` | `on` | 旧参数别名。`off` 等价于 `profile=none`；两者同时给出时以 `profile` 为准。 |

无法识别的 `profile` 取值返回 **400**，不会静默回退。当 Content-Type 为
`application/octet-stream` 时 `profile` 被忽略：body 已是打包好的帧，原样写入。

`retro` 需要约 1.9 MB PSRAM（work + mask + 误差缓冲），而 `default` 只有误差
缓冲。分配失败时返回 **422**，body 带 `"hint":"retro requires more PSRAM"`。

### 两者怎么选

没有绝对优劣，差别在优化目标：

| | `default` | `retro` |
|---|---|---|
| 目标 | 保真 | 风格化、胶片颗粒 |
| 冷色区域（天空、水面） | 被扩散成红色噪点 | 掩码限制为黑白 |
| 高光 / 暗部 | 可能压成纯白 / 纯黑 | 抬升并压缩动态范围 |
| 适合 | 暖调主体、通用场景 | 含大面积冷色的图 |

要交互式并排对比，用上传页 —— 页面上两个效果同时渲染，由用户选一个推送。
两种方案在固件、浏览器、`tools/convert_image.py` 三端逐字节一致，
详见 `docs/RETRO.md`。

上传页还可以在两套量化器之前调整曝光、饱和度、对比度和三个控制点的影调曲线，
然后推送已打包 raw 帧。曲线固定黑白端点，调整暗部/中间调/高光的亮度；
曲线偏离默认直线时，浏览器 RETRO 跳过其内置影调曲线，避免叠加。
默认参数不改变原量化结果。
这些调整目前仅在浏览器生效，直接向 API 上传 JPEG/PNG 或定时 pull JPEG/PNG
不应用网页参数。现有三端逐字节一致保证针对量化器收到的**同一 RGB888 输入**；
若要不同客户端对调色后的源图也一致，还须同步预处理参数及其实现。

| 状态码 | 含义 |
|---|---|
| 202 | 已接受，异步刷新（约 30 s） |
| 400 | 长度/格式错误，或 `profile` 取值非法 |
| 401 | 无/错 token |
| 409 | 刷新中，body 含 `retry_after_s` |
| 415 | 不支持的 Content-Type |
| 422 | 解码/量化失败 |
| 429 | 距上次刷新不足 `min_interval_s`，带 `Retry-After` 头 |

## GET /api/v1/status

```json
{"busy":false,"last_update":1726..., "battery_mv":3902,"ip":"192.168.1.66",
 "ssid":"Home","mode":"sta","sleep_in_s":241,"min_interval_s":60,
 "idle_timeout_s":300,"post_refresh_grace_s":120,"sched_wake_s":0,"batt_low_mv":3400,
 "next_allowed_update":1726...,"stay_awake":false,"boot_count":7,
 "auth_open":false,"profiles":["default","retro","none"]}
```

`profiles` 列出本固件支持的量化方案，调用方可直接发现能力而不必试探。

## GET /api/v1/pull 与 POST /api/v1/pull

均需要设备 Bearer token（开放模式除外）。`GET` 返回保存的 URL、量化方案和
定时周期，例如：

```json
{"url":"http://192.168.1.20/frame.jpg","profile":"retro","interval_s":3600}
```

`POST` 接受 JSON 对象，`url` 必填，`profile` 可选（`default`、`retro`、
`none`），`interval_s` 可选。首次配置 URL 时如计时器未启用则默认 3600 秒；
`"url":""` 关闭定时拉取。周期不得低于当前最短刷新间隔，最长 604800 秒。
配置持久化到 NVS。计时唤醒只尝试 STA，联网/下载失败时保留屏上旧图并回睡；
按键唤醒和冷启动仍进入正常网页/API 服务窗口。

首版仅支持**可信局域网 HTTP**，尚不支持需要证书校验的 HTTPS；URL 最长
256 字符，不跟随重定向，不支持 chunked 或未知长度响应。图片服务须返回
`200`、不超过 2 MiB 的 `Content-Length`，以及 `Content-Type` 为
`application/octet-stream`（严格 30000 字节固定 2bpp 面板色码）、
`image/jpeg` 或 `image/png`。raw 不再量化；JPEG/PNG 使用与
`/api/v1/display` 相同的设备端量化器。帧字节不变则跳过全刷。
定时唤醒期间不启动网页服务器；HA 回推与 ETag/304 尚未实现。

## POST /api/v1/sleep

- `{"delay_s": N}` — N 秒后进入深度睡眠；`0` 表示当前刷屏完成后立即休眠
- `{"stay_awake": true|false}` — 常醒模式（RTC 保持，重启保留）
- 可设置一个或多个持久化参数：`{"idle_timeout_s":300,
  "post_refresh_grace_s":120,"min_refresh_interval_s":60,"sched_wake_s":0,
  "batt_low_mv":3400}`。`min_refresh_interval_s` 不能低于固件安全下限；响应会返回全部生效值。

## POST /api/v1/token — 轮换 token，返回 `{"token":"..."}`

## POST /api/v1/auth — 开放模式开关

`{"open": true|false}`：开启后 `/api/v1/*` 免 Bearer 鉴权（家用简化）。
AP 模式可直接调用；STA 模式需 token。`/api/v1/status` 与 `/setup-info`
中的 `auth_open` 字段反映当前状态。

## AI 调用约束（§6.4）

1. 设备可能深睡：推送前先 `GET /api/v1/status`，**3 s 无响应即视为睡眠**，
   提示用户按 BOOT 键唤醒或等待定时唤醒窗口。
2. 刷新完成后设备再醒 `POST_REFRESH_GRACE_S`（默认 120 s）随后可能深睡，
   不要假设设备长期在线。
3. 桌面常供电场景先调 `POST /api/v1/sleep {"stay_awake":true}`。
4. 最小调用示例见 `tools/push_image.py`。

## 像素格式速查（§3）

2bit/px：0=黑 1=白 2=黄 3=红；每字节 4 像素 MSB 优先；行优先；
整帧 400×300/4 = 30000 字节。参考实现：`tools/convert_image.py`。

**所有 profile 使用同一套面板线格式。** RETRO 在匹配色盘内部使用红=2、黄=3，
打包时会把它们交换回面板固定色码。下列 RGB 是量化/预览用的值，不是线格式：

| 线上色码 | 面板颜色 | `default` 匹配 RGB | `retro` 匹配 RGB |
|---|---|---|---|
| 0 | 黑 | (0,0,0) | (35,31,32) |
| 1 | 白 | (255,255,255) | (233,231,222) |
| 2 | 黄 | (255,210,0) | (229,197,79) |
| 3 | 红 | (200,30,30) | (193,80,62) |

raw 帧本身不含 profile 标记；解码时按面板色码还原颜色，预览时可另选匹配的
RGB 调色盘。
