# hac4889 — カメラ制御ソース（勉強会・特別公開）

Augentix **HC1703L** ベースのWi-Fiカメラを、自作コードで動かすための制御ツール群（C言語）。
この勉強会のために、**本来は非公開のソースを特別公開**しています。

> ⚠️ 自己所有・許可された隔離環境でのみ使うこと。外部ネットワークや他人の機器には使わない。

## 入っているファイル

- `ptz_move.c`
- `ptz_test.c`
- `snapshot.c`
- `snapshot_reference.c`
- `camserver.c`

どれが何をするプログラムかは、**ソースを読んで自分で探ってみよう**。
ヒントは勉強会のスライドで順番に出していきます。

## ビルド（クロスコンパイル）

`zig` が必要（`brew install zig` または `winget install zig.zig`）。
static なので、実機にコピーするだけで動きます。

```sh
zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -Os -static -s -o out <ファイル名>.c
```

対象ハード: ARMv7 Cortex-A7 / Linux 3.18.31 / uClibc。

---

*目的は「自分の操作で、目の前の実機が物理的に動く」を体験すること。FLAGや得点はありません。*
