# rev.4 monitor (M5Stack CoreS3)

rev.4 基板の CH552E が TXOUT に出す `<bias>, <P>, <N>` 行を M5Stack CoreS3 で受け、
アナログメーター風に表示します。中央が中性、負電荷（N）で針が左へ、正電荷（P）で右へ振れ、
針と中央の間を負なら水色、正なら赤の扇形で塗ります。針は受信した `bias` にそのまま追従します（慣性なし）。
1 秒以上行が届かないと `NO SIGNAL` を表示して針を中央に戻します。
基板には RXIN 経由で `interval 32` を送り、出力間隔をフレームレート（約 32 fps）に合わせます。

```
rev4/monitor/
├── README.md
└── m5cores3/            ESP-IDF プロジェクト
    ├── build.sh         ビルド
    ├── upload.sh        書き込み
    ├── CMakeLists.txt
    ├── sdkconfig.defaults
    └── main/
        ├── app_main.cpp     UART 受信タスク、メインループ
        ├── config.hpp       配線、データ形式、針の定数
        ├── line_parser.*    行のパース（改行で同期）
        └── meter_view.*     M5GFX による描画
```

## 配線

| rev.4 基板 J1/J2 | CoreS3 Port A (Grove) | 方向 |
|---|---|---|
| pin 1 RXIN | G1 | CoreS3 → 基板（コマンド） |
| pin 2 TXOUT | G2 | 基板 → CoreS3（CSV） |
| pin 4 GND | GND | |

G2 は内部プルアップを有効にしています。TXOUT は基板上の分圧で約 3.4 V に落ちた 5 V 系信号です。
RXIN は CH552E の P1.6 に直結で、プルアップはありません（R41 未実装）。CoreS3 の 3.3 V 出力で
直接駆動できます（CH552 の VIH は 5 V 動作時 2.4 V min）。
基板の MCU は USB 給電時のみ動くので、基板側にも USB を挿してください
（Grove の 5V を J1 pin 3 に繋いで CoreS3 から給電することも可能です）。

## 受信データと出力間隔

1 行の意味は [firmware/README.md](../firmware/README.md) のとおりです。針の位置は `bias / 65536`
で決め、正規化や回路定数は CoreS3 側には持ちません。右上の数値は `bias` を −100.0〜+100.0 に
換算したものです。`P`/`N` は 8.8 固定小数なので 256 で割って
ADC カウント（0〜255.0）として小数 1 桁で表示します。

出力間隔は `main/config.hpp` の `REQUEST_INTERVAL_MS`（32 ms）です。信号が現れたとき
（起動時、ケーブル接続時、信号断からの復帰時）に `interval 32` を送り、その後も受信行数/秒が
期待値（約 31）から 25 % 以上外れている状態が 1 秒続いたら再送します。基板の USB を抜き差しすると
CH552E がリセットされて 100 ms に戻るため、その復帰のためです。

## 必要なもの

- ESP-IDF v5.5（環境変数 `IDF_ROOT` に esp-idf ディレクトリを設定。親ディレクトリでも可）
- M5Unified / M5GFX は初回ビルド時に IDF Component Manager が取得します（`main/idf_component.yml`）
- WSL2 から書き込む場合は Windows 側に usbipd-win

## ビルド

```sh
cd rev4/monitor/m5cores3
./build.sh                 # build/staticmeter_monitor.bin
```

`build/`、`managed_components/`、生成される `sdkconfig` は git の追跡対象外です。
設定を変えるときは `sdkconfig.defaults` を編集して `sdkconfig` を削除してからビルドします。

## 書き込み

CoreS3 を USB で接続します（ESP32-S3 内蔵の USB-Serial/JTAG として見えます）。

WSL2 の場合は Windows 側（管理者 PowerShell）で WSL に渡します。

```powershell
usbipd list                                  # 「USB JTAG/serial debug unit」の BUSID を確認
usbipd bind --busid <BUSID>                  # 初回のみ
usbipd attach --wsl --busid <BUSID>
```

```sh
./upload.sh                # /dev/ttyACM0
./upload.sh /dev/ttyACM1   # ポート指定
```

ログは同じポートに 115200 bps で出ます。1 秒ごとに受信値、受信した行数/秒、フレームレート、
1 フレームあたりの描画時間・バス待ち時間を 1 行表示します。

```
ok bias=-5309 N=22.5 P=5.1 | rx 31 lines/s | 32.4 fps, draw 6600 us, bus wait 5850 us
```

`rx` が 31 前後なら `interval 32` が効いています。10 前後のままなら RXIN（G1）の配線を確認してください。
画面はフレームごとに最新の 1 行を表示するので、送信がフレームレートより速くても問題ありません。

## 描画の仕組みと性能

パネル（ILI9342C）への SPI は 40 MHz が上限で（80 MHz では全画素が化けることを読み戻しで確認）、
全画面 320×240×16 bit の転送に 31 ms かかります。これがフレーム周期の下限で、約 32 fps です。

描画と転送を重ねるため、画面を上下 2 本のストリップ（320×120、各 75 KB）に分け、
DMA 可能な内部 RAM のバッファ 2 面を交互に使います。一方のストリップを `writePixelsDMA` で
送っている間に、もう一方へ次のストリップを描きます。各レイヤー（扇形、目盛り、針、文字）は
ストリップごとに y オフセットをずらして全部描き、はみ出す部分はキャンバスのクリップに任せています。
扇形と目盛りの円弧は M5GFX の `fillArc` ではなく、行ごとに x 区間を計算して水平線を引く自前の
`fillSector` で塗っています（`fillArc` は狭い角度で塗り残しが出るため）。

1 フレームの描画は約 6.5 ms（2 ストリップ分）、残りはバス待ちです。CPU 負荷は 2 割程度なので
2 コア化はしていません。

## メモ

- PSRAM は使っていません（手元の個体で Octal PSRAM の初期化に失敗したため無効化）。
  全画面 150 KB のバッファを 2 面取ろうとすると内部 RAM の連続領域が足りないため、半分ずつにしています。
- 針の振れ角や要求する出力間隔は `main/config.hpp` で変えられます。ADC のフルスケールは
  ファームウェア側（`firmware/src/main.c`）にあります。
- パネルのリフレッシュとは同期していないので（CoreS3 には TE 信号が出ていません）、
  針が速く動くときに上下ストリップの境界付近でわずかなずれが見えることがあります。
