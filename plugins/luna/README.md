# ルナ（lunA）マップタイルデバッガ 0.1.0

ルナは、目で追うハウンド。目がいいので、マップとタイルを見張ります。

ゲームの画面の、うらがわを見る番犬です。
変わったタイルに印をつけて、前のコマにさかのぼれます。

![窓](images/window.png)

（絵は、自作ゲーム「ホタルとハチ」です）

## 使い方

**MusashiGB 0.9.1 から**使えます。

1. `tool_luna.dll` を、MusashiGB の `plugins` フォルダに入れる
2. ゲームを開いて、メニューから「ルナ」を開く
3. おかしいと思ったら「止めて見る」。窓だけが止まり、ゲームは動いたままです
4. 下の棒を引っぱるか、「◀ 印」で、変わった所へもどる

| キー | すること |
|---|---|
| ← → | 1 コマ動かす |
| ↑ ↓ | 前と次の印へ |
| スペース | 止めて見る／今にもどる |

**バグを追う時は、先にルナを開いておいてください。** 開く前のコマは見られません。

## 見え方

- マップは、画面に出ている所を大きく見せます。「32 × 32 の全体を見る」で、マップの全部に切りかわります
- 画面の途中で位置を変えるゲーム（上下で動きがちがう場面など）は、コマの終わりの位置で見せます
- 色は、ゲームが決めた元の色です。MusashiGB の画面は、液晶に似せて色を直しているので、少しちがって見えます
- 場面の切りかえで真っ白になっている時は、「灰色で見る」で中が見えます

## 印の意味

- **太いわく**：いつもと違う変化。画面に見えている所で、それまで変わっていなかった所が変わった
- **細いわく**：変わった所
- **下の棒の灰色**：場面が切りかわった

わくの色は、後ろの絵の反対色です。上のボタンで、オレンジに変えられます。
「点滅」を入れると、太いわくが 1 秒に 1 回、ゆっくり点滅します。

印は「変わった」というだけです。**こわれているかどうかは、あなたの目で決めてください。**
うらのマップに描いておいて、表と入れかえるゲームでも、入れかわったコマで印がつきます。
会話の窓やメニューにも、印がつきます。歩いて画面の外に書き足された所と、動く絵には、印をつけません。

## できること、できないこと

- 本体が、ゲームを 1 コマ動かすたびに記録します。パソコンが忙しくて受け取りが遅れると、60 コマより前の絵は抜けますが、変わった所の印は残ります
- **コマの境目で見える変化を拾います。1 コマの中で変わって、同じコマの中で元に戻った変化は、まだ拾えません**
- 2P で遊んでいる時は、1P の画面だけを見ます
- ゲームは巻きもどりません。もどるのは、ルナの窓だけです

## 覚えたもの

- 開いている間だけ、メモリの中に覚えます（256 MB まで。こえたら古い方から消します）
- 窓を閉じると、0 で上書きしてから手放します。ゲームを開き直す、リセットする、ステートを読む、の時も、前の分を消します
- ファイルは作りません
- Windows がメモリの中身を一時的にディスクへ置くことは、止められません

## スタンプ

画面の絵の上に、「lunA」のスタンプが出ることがあります。こわれたわけではありません。
見えた絵が、素材として使われにくくするためです。少し待つと消えます。

スタンプのために、キーボードのキーを 2 つだけ見ています。打った文字は見ません。何も記録しません。

## 作り方

`sh build.sh`（clang、lld、llvm）。試験も動きます。

作者：**Se1naxX**　使う条件：[MIT](../../LICENSE)

---

# lunA, a map and tile debugger

lunA is a sighthound. She has sharp eyes, so she keeps watch over the maps and tiles.

lunA shows the tiles and maps behind the screen, marks what changed, and lets you step back through past frames.

- Needs MusashiGB 0.9.1 or later.
- Put `tool_luna.dll` in the `plugins` folder of MusashiGB, open a game, then open lunA from the menu.
- Keys: left/right step one frame, up/down jump between marks, space freezes the view. The game keeps running.
- Marks use a color opposite to the picture behind them (or orange), and can blink slowly. Thick means unusual, thin means changed.
- The map view zooms to the screen area; a button shows the whole 32 x 32 map. "Gray" shows the tiles when a fade makes everything white. Colors are the raw game colors.
- A mark only says that something changed. You decide whether it is broken.
- MusashiGB records every frame it runs. If lunA falls more than 60 frames behind, older pictures are dropped but their change marks are kept.
- Changes seen between frames are caught. A change that is undone within the same frame is not caught yet.
- In linked play, only the screen of 1P is shown.
- Everything is kept in memory (up to 256 MB) and cleared when the window closes. No files are written. Windows may still page memory to disk.
- A "lunA" stamp may appear over the pictures for a few seconds. It is not a fault: it is there so that the pictures are not reused as material. For this lunA checks two keys of the keyboard only. It never looks at what you type and records nothing.
