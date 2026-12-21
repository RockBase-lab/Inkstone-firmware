# Inkstone-firmware

[English](README.md) | 简体中文

Inkstone-firmware 为RockBase-iot 为其系列墨水屏设备开发的本地固件，当前支持ESP32 平台。
该项目目前独立于后台服务器运行，后续可配套 Inkstone 云平台使用。

当前Inkstone-firmware 实现了 NM-EPD 系列墨水屏的本地图传固件：零安装、纯本地。配网后浏览器打开设备页面：http://inkstone.local，
选图 → 裁剪 → 预览 → 上传刷屏；AI / 脚本通过带鉴权的 HTTP API 直推。

## 项目特点：

- 设备自托管上传页（STA `inkstone.local` 或 AP `192.168.4.1`），按设备型号用四或六色 Floyd–Steinberg 抖动，预览后发送同一帧数据；页面中英双语（默认英文）。
- 四色屏额外支持 RETRO 抖动，可与 Floyd–Steinberg 并排对比；六色屏使用六色调色板。
- `/api/v1/*` Bearer 鉴权 API，raw / JPEG / PNG 三通道，限频保护（ MIN_REFRESH_INTERVAL_S = 60 s），窗口式深度睡眠；
- 支持开放模式（`POST /api/v1/auth {"open":true}`，家用免 token）。
- **支持多 board 框架**：板级常量全部在 `src/boards/*.h`，新增Board参考 [docs/PORTING.md](docs/PORTING.md)。
- **便捷访问**：配网后直接访问 `inkstone.local`，无需查询设备 IP。AP 热点仍为 `Inkstone-XXXXXX`，用于配网时区分设备；同一局域网内只应有一台使用该固定 mDNS 名称的设备。
- 多色预览（如6色墨水屏），支持多分辨率屏幕；
- 通过 API 直推图像，支持 AI 与脚本调用。

## 构建

```bash
pio run -e nm-epd-420-4c        # 编译 + 产出 inkstone-nm-epd-420-4c.bin（0x0 合并固件）
pio run -e nm-epd-420-4c -t upload
pio run -e NM-EPD-420-6C       # 产出 inkstone-NM-EPD-420-6C.bin（0x0 合并固件）
```

**NM-EPD-420-6C** 使用 400×300 的 HINK-T042A02（SSD2693ZA），仅支持全刷。
设备网页自动识别型号，也可手动选择六色屏预览；发送的是预览所用的同一份 60,000 字节原生 4bpp 帧。
自行调用原始帧接口时，色码为黑 `0`、白 `1`、黄 `2`、红 `3`、蓝 `5`、绿 `6`，偶数列在高半字节。

**硬件注意：不要把该屏直接插到原版 NM-EPD-420 V1.0 后上电。** 原板把屏端第 16 脚接到了 3.3 V，升压回路也与屏厂参考不同。仅用于已完成电气适配的板卡或转接板。

构建基线：pioarduino 54.x（arduino-esp32 3.1 + IDF 5.3），与
[RockBase-iot/NM-EPD-420](https://github.com/RockBase-iot/NM-EPD-420)
factory 固件一致；依赖 GxEPD2 1.6.8 / JPEGDEC / PNGdec。

## 目录

```
src/boards/      板级定义（board.h 调度，硬件 Ground Truth）
src/display/     display_service（GxEPD2 直写 + 异步刷新）+ image_pipeline（解码量化）
src/net/         wifi_portal（STA/AP/NVS/mDNS）+ web_server + api_server
src/power/       sleep_manager（窗口式深睡）+ battery（ADC）
web/             uploader.html（单文件上传页，构建时 gzip 内嵌）
tools/           convert_image.py（黄金基准）/ push_image.py（AI 调用示例）
scripts/         PlatformIO 构建钩子（页面内嵌 + 固件合并）
docs/            API.md / SLEEP.md / PORTING.md / 项目计划
```

## 快速上手

1. 烧录后无凭据自动开热点 `Inkstone-XXXXXX`（XXXXXX=设备 MAC 后三字节，
   密码 12345678），浏览器开 `http://192.168.4.1` 配网。
2. 配网后访问 `http://inkstone.local` 传图。
3. API token 在 AP 页面与串口日志中查看；调用方式见
   [docs/API.md](docs/API.md) 与 `tools/push_image.py`。
4. 休眠行为见 [docs/SLEEP.md](docs/SLEEP.md)。

![Inkstone Web](docs/images/inkstone.png)

