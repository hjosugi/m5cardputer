# m5cardputer

M5Stack Cardputer ADV で使う自作ファームウェアと、Unit の確認ツール、既存のアプリを残して書き込む手順をまとめたリポジトリです。[hjosugi/m5stack](https://github.com/hjosugi/m5stack) から Cardputer の部分を分けました。

| やりたいこと | 読む場所 |
| --- | --- |
| Joystick2、Mini OLED、Mini PDM をつないで確認する | [Unit の確認](docs/unit-checker.md) |
| 電源、充電、キー操作、工場出荷時への復元 | [Cardputer ADV の基本操作](docs/cardputer-adv.md) |
| M5Launcher や Bruce を入れる | [ファームウェアの構成](docs/cardputer-firmware-guide.md)、[固定版の一覧と導入](docs/cardputer-firmware-collection.md) |
| 音を消す | [ミュート](docs/cardputer-mute.md) |
| Bruce の ADV 対応を調べる | [Bruce 1.16](docs/bruce-cardputer-adv.md) |
| ほかの公開アプリを探す | [コミュニティソフトの見方](docs/cardputer-community-software.md) |
| PC の画面を映す | [PC 画面リンク](screen-link/README.md) |
| 実機で確かめたこと | [作業記録](docs/work-log.md) |

LoRa の Cap を付けている場合、国内の条件に合う周波数と出力を確認するまで送信しないでください。このリポジトリのスケッチは LoRa を初期化しません。

## 準備

Nix が必要です。Arduino Core とライブラリは固定した版を `.local/` に入れます。

```bash
nix develop
task arduino:setup
```

## 書き込み先を登録する

Cardputer を 1 台だけ USB でつなぎます。登録後は、USB シリアル番号が違う機器への書き込みを拒否します。

```bash
task device:init
task device:select MODEL=cardputer-adv
task device:backup:run
```

`device:backup:run` は 8 MB の全 Flash を約 2 分で保存します。バックアップには Wi-Fi の設定が含まれることがあるので、`.local/` の外へ出さないでください。

ポートの権限エラーが出たら `task device:grant` を実行します。

## 構成

| ディレクトリ | 内容 |
| --- | --- |
| [`firmware/UnitChecker/`](firmware/UnitChecker/) | Grove の Unit を確認するスケッチ |
| [`firmware/CardputerToolkit/`](firmware/CardputerToolkit/) | Snake、Wi-Fi と BLE のスキャン、本体情報 |
| [`screen-link/`](screen-link/) | PC の画面を受信して表示するスケッチ |
| [`scripts/`](scripts/) | 登録、バックアップ、書き込み、復元 |

`task check` は静的検査と単体テスト、`task arduino:build:all` は全スケッチのビルドを行います。どちらも実機に触れません。

## ライセンス

[MIT](LICENSE)
