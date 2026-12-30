# 1.54 英寸黑白墨水屏 · ESP32-S3

这份 ESP-IDF 工程用于 **JD79660CA、200 × 200、黑白屏**。保留转接板的 CHANGE 控制。程序只有测试图和全白两个页面，使用模组内置的温度补偿全刷波形，不含高刷、动画、键盘演示或 E6 彩色驱动。

![实机所用绘图函数在主机上生成的目标像素](docs/test-card.png)

## 操作

1. 上电或复位时松开 BOOT。开机自动显示「1.54」、200×200、反白 BW、棋盘格和三组条纹。
2. 等首次刷新结束，短按 BOOT（GPIO0）并松开，全屏刷白。
3. 再短按一次回到测试图。刷新过程中按键不排队，长按不会连续切换。

## 接线

| 信号 | BUSY | RST | DC | CS | CLK | SDA | CHANGE | BOOT |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| GPIO | 47 | 38 | 39 | 40 | 41 | 42 | 11 | 0 |

CHANGE 高电平关闭附加 VCI，低电平选择 BW。它连接转接板的 PMOS 控制端。使用带适配供电和升压电路的转接板，逻辑电平为 3.3 V，主控和转接板共地。SDA 同时承担写入和读回，DC 独立。BUSY 低忙高闲。请在接好 BW 屏后再上电。

[引导程序](bootloader_components/screen_supply/hooks.c) 先将 CHANGE 置高并保持。应用确认初值后拉低，校验电平和保持状态。面板完成刷新后关闭升压并进入深睡，CHANGE 仍保持低电平。若芯片版本或通信异常，驱动尝试关闭 BW 附加供电。GPIO11 通过 RTC PAD 保持。若改变 CHANGE 引脚，需要同步调整引导和应用的 RTC 保持位。GPIO39～42 已用于屏幕，避免同时接外部 JTAG。

## 构建与烧录

使用 ESP-IDF 5.5.4，Flash 设置为 16 MB，DIO。工程已固定目标为 `esp32s3`。从本目录运行，命令中的 COM 端口请替换为当前板子的端口。

```powershell
idf.py build
idf.py -p COM7 flash monitor
```

串口波特率为 115200。支持 UART0 和原生 USB Serial/JTAG，COM7 仅为示例。首次安装要同时写入引导程序、分区表和应用。压缩包的 `firmware/` 提供以下镜像。

| 文件 | 起始地址 | 说明 |
| --- | --- | --- |
| `bootloader.bin` | `0x0` | 含 CHANGE 上电保持逻辑 |
| `partition-table.bin` | `0x8000` | 本工程分区表 |
| `bw154_s3_display.bin` | `0x10000` | 应用镜像，已有匹配的引导程序和分区表时可单独更新 |
| `bw154_s3_full_0x0.bin` | `0x0` | 上述三段合成的空板镜像，会覆盖区段间的 NVS 等数据 |

选择三段烧录或空板整包烧录其中一种。若需要保留原有数据区，先核对分区表，使用三段烧录。

## 驱动用法

- [引脚定义](components/bw154/include/pin_map.h) 包含 `screen_change_switch`。SPI2 由驱动独占。
- [主程序](main/main.c) 在一个任务中调用 `bw154_init()`、`bw154_show(bw154_test_card)` 和 `bw154_clear_white()`。换图时替换 [test_card.c](main/test_card.c) 的行回调即可。
- [显示接口](components/bw154/include/bw154.h) 每次请求 8 行，每行 25 字节。图像按从上到下、从左到右排列，最高位在左，1 为白，0 为黑。必须填满这 8 行，回调返回后不再访问传入的缓冲区。
- [驱动](components/bw154/jd79660.c) 按供应商的 `1D54_BW_JD79660_200x200_Code.c` 全刷流程读温度、选择模组内置波形。把 1 位黑白像素就地展开为每像素 2 位，00 黑、11 白。单次 DMA 条带 400 字节，共 25 条，无整屏帧缓冲。400 字节是图像工作区大小。

## 验证

2026-12-30 已通过 ESP32-S3 编译、固件镜像检查和主机测试。面板协议与绘图代码和通过实屏验收的 H2 版一致。此版尚未在 S3 转接板上实测。实机首次上电应依次看到 `CHANGE GPIO11=0 held`、`REV=880201/880201`、`fnv=18843ba5`、`BW154_DONE mode=card` 和 `BOOT GPIO0 ready`。

使用支持 C11 的 GCC 和 Python 3 执行 `python tests/run.py`。主机测试模拟按键消抖、测试图 → 刷白 → 回图、像素编码、11 个温度边界以及版本异常、传输中断、BUSY 不响应、BUSY 卡住和休眠失败。测试图的 10,000 字节传输数据 FNV-1a 为 `18843ba5`，全白为 `797c94f5`。

[镜像校验记录](validation/images.json) · [第三方软件说明](THIRD_PARTY.md)
