# rev.4 firmware (CH552E)

ADC 2ch を連続サンプリングし、出力間隔ごとの平均を USB CDC（仮想 COM ポート）と
TXOUT（P1.7、UART 115200 bps 8N1）に同じ CSV 行で出力します。

```
<bias>, <P>, <N>\r\n        例: -12345, 1280, 5632
```

| 列 | 範囲 | 意味 |
|---|---|---|
| `bias` | −65536〜+65536 | 極性の偏り。`P/P_full − N/N_full` を ±1 でクランプし 65536 倍したもの。負 = 負電荷側 |
| `P` | 0〜65280 | ADC_P の平均値。小数部 8 bit の固定小数（256 = 1 LSB） |
| `N` | 0〜65280 | ADC_N の平均値。同上 |

- `ADC_N`: P1.5/AIN2。LVL_N（青 LED、負電荷側）を 100k/470k で 0.82 倍したもの
- `ADC_P`: P1.4/AIN1。VCC − LVL_P（赤 LED、正電荷側）を Q19 で反転・シフトして 0.83 倍したもの
- どちらも 8 bit（0〜255 = 0〜VBUS）。メインループの空き時間で両チャネルを交互に変換し続け
  （1 組あたり約 75 µs）、出力間隔分を平均します。間隔が短いほどサンプル数が減り、小数部が粗くなります。
- `P_full`/`N_full` は回路定数から求めたフルスケール（約 178.5 / 約 201.9、`src/main.c` の
  `ADC_FULL_P_88` / `ADC_FULL_N_88`）です。VBUS が 5 V からずれると比例してずれます。

## コマンド

RXIN（P1.6、J1/J2 の pin 1）と USB CDC のどちらからでも、CR か LF で終わる行として受け付けます。
エコーや応答はありません。不正な行は無視します。

| コマンド | 内容 |
|---|---|
| `interval <ms>` | 出力間隔を設定（10〜10000 ms、範囲外はクランプ、デフォルト 100）。平均の積算をやり直してから新しい間隔で出力を再開します |

GPIO は P1.4/P1.5/P1.6 を純入力（プルアップなし）にしています。P1.6 = RXIN に 5 V プルアップが
掛からないようにするためです（3.3 V 機器を直結する前提。CH552 の VIH は 5 V 動作時 2.4 V min）。
P1.7 = TXOUT は UART1 の TXD1 が駆動し、アイドル High です。

## 必要なもの

- SDCC 4.x（`sudo apt install sdcc`）
- [Blinkinlabs/ch554_sdcc](https://github.com/Blinkinlabs/ch554_sdcc)（既定の場所は `~/repo/Blinkinlabs/ch554_sdcc`、別の場所なら `make CH554_SDCC=/path/to/ch554_sdcc`）
- [wchisp](https://github.com/ch32-rs/wchisp)（`cargo install wchisp`）
- WSL2 の場合は Windows 側に [usbipd-win](https://github.com/dorssel/usbipd-win)（`winget install usbipd`）

## ビルド

```sh
make            # build/staticmeter.bin / build/staticmeter.hex
make clean      # build/ を削除
```

## 書き込み

### 1. ブートローダに入れる

- 初回: **Boot (SW5) を押しながら USB を挿す**。VID 4348 / PID 55E0 のデバイスとして現れます。
- 2 回目以降: ファームが動いていれば CDC ポートに対する「1200 bps タッチ」でブートローダに飛びます。

  ```sh
  make boot PORT=/dev/ttyACM0
  ```

  中身は `stty -F $PORT 1200 hupcl` だけなので、Windows 側なら `mode COMx: baud=1200` を叩いて閉じるか、
  任意のターミナルで 1200 bps で開いて閉じるのでも同じです。

### 2. WSL2 に USB を渡す（Windows 側 PowerShell、管理者）

```powershell
usbipd list                                    # BUSID を確認（4348:55e0 がブートローダ、1a86:5722 がアプリ）
usbipd bind --busid <BUSID>                    # 初回のみ
usbipd attach --wsl --busid <BUSID> --auto-attach
```

ブートローダ ⇔ アプリで USB デバイスが切り替わるので、`--auto-attach` を付けた
ウィンドウを開いたままにしておくと再接続のたびに自動で WSL 側に渡されます。
Windows 側のドライバは usbipd が WinUSB 相当で横取りするので、Zadig は不要です。

WSL 側で `sudo` なしで書き込むには udev ルールを入れます（systemd 有効の WSL が前提）。

```sh
sudo cp 99-wch-isp.rules /etc/udev/rules.d/
sudo udevadm control --reload && sudo udevadm trigger
```

### 3. 書き込む

```sh
wchisp info          # チップが見えることを確認
make flash           # = wchisp flash build/staticmeter.bin
```

書き込み後は自動でアプリが起動し、CDC デバイス（1a86:5722、"Electrostatic Level Meter"）として
再列挙します。Linux では `/dev/ttyACM0`、Windows では COMx になります。

## 読み出し

```sh
cat /dev/ttyACM0
# または
python3 -m serial.tools.miniterm /dev/ttyACM0 115200
```

ボーレートの設定値は無視されます（USB なので何でも同じ）。ただし **1200 bps だけはブートローダ
突入のトリガ**なので、通常の読み出しでは使わないでください。

TXOUT（J1/J2 の pin 2）からは USB の接続有無に関係なく同じ行が 115200 bps で出ています。
出力間隔を変えるには `interval 32` のような行を送ります（USB でも RXIN でも可）。

```sh
printf 'interval 32\r\n' > /dev/ttyACM0
```

## ファイル

| ファイル | 内容 |
|---|---|
| `src/main.c` | 初期化、1 ms タイマ、ADC サンプリング、固定小数の平均と bias の計算、CSV 出力、コマンド解釈、ブートローダジャンプ |
| `src/usb_cdc.c/.h` | USB CDC-ACM（WCH の例をベースに、UART ブリッジを外して API 化） |
| `Makefile` | ビルド（中間生成物とバイナリは `build/`、git 追跡対象外） |
| `99-wch-isp.rules` | udev ルール |

## メモ

- クロック 24 MHz（内蔵 RC）。
- XRAM は 0x0000〜0x00FF を USB の DMA バッファに固定で使い、残りをコンパイラに渡しています。
  内部 RAM（128 バイト）は USB スタックとスタックで手一杯なので、積算値や行バッファなど大きめの変数は
  `__xdata` に置いています。
- UART1 は受信割り込みで 16 バイトのリングバッファに溜め、メインループで解釈します。
  送信はブロッキング（1 行約 1.9 ms）で、その間はサンプリングが止まります。
- VID/PID は WCH の CDC サンプルのものを流用しています。配布する場合は自前の PID に差し替えてください。
