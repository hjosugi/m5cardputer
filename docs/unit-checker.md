# Unit の確認

Cardputer ADV の Grove 端子に Unit を 1 台ずつつなぎ、動作を確かめます。

## 書き込む

`app:list` で、最新のバックアップにあるアプリの枠を表示します。`ota_` の付いた枠から、入れ替えてよいものを選びます。

```bash
task app:list
task checker:install:run SLOT=nemo32
```

選んだ枠と起動先だけを書き換えます。M5Launcher、ほかのアプリ、保存した設定は残ります。元のアプリへ戻すときは次を使います。

```bash
task app:restore:run SLOT=nemo32
```

M5Launcher の区画がない本体では `app:list` に枠が出ません。先に [ファームウェアの構成](cardputer-firmware-guide.md)を確認してください。

## 確認する

Joystick2 をつないで起動すると、スティックの画面から始まります。キーで画面を切り替えます。

| キー | 画面 | 正常なとき |
| --- | --- | --- |
| `1` | I2C スキャン | Joystick2 は `0x63`、Mini OLED は `0x3C` が出る |
| `2` | Joystick2 | 倒した向きに点が動き、押すと緑になる |
| `3` | Mini OLED | OLED に枠と `OK` が出る |
| `4` | Mini PDM | 話しかけると棒が伸びる |
| `0` | メニュー | |

Mini PDM は I2C の機器ではないので、スキャンには出ません。Unit を挿し替えるときは、先に `0` でメニューへ戻します。

## PC から値を読む

USB シリアル（115200 baud）にも同じ値が出ます。キーと同じ文字を送ると画面が切り替わります。

```bash
task device:monitor:run
```

```text
JOY online=1 fw=1 raw=32520,32450 x=0 y=0 button=0 presses=0 range=0..0,0..0 errors=0
```

- `x`、`y`: Unit が補正した値。中央が 0、端がおよそ ±4095。
- `button`: 押している間は 1。
- `range`: 画面を開いてからの最小値と最大値。一回りさせて、4 方向とも 0 から離れれば正常。
- `errors`: 読み取りに失敗した回数。増え続けるときはケーブルを挿し直す。

## 配線

| Grove の線 | Cardputer ADV | I2C | Mini PDM |
| --- | --- | --- | --- |
| 黄 | G2 | SDA | Data |
| 白 | G1 | SCL | Clock |
| 赤 | 5V | 電源 | 電源 |
| 黒 | GND | GND | GND |

出典: [Unit Joystick2](https://docs.m5stack.com/en/unit/Unit-JoyStick2)、[Unit Mini PDM](https://docs.m5stack.com/en/unit/pdm)、[M5Unit-Joystick2](https://github.com/m5stack/M5Unit-Joystick2)
