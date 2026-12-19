# DirectX 12 コンピュートシェーダーで描く渦巻銀河

262,144 個の粒子で、回転する渦巻銀河を描く C++20 / HLSL のサンプルです。コンピュートシェーダーが各粒子の位置、大きさ、発光色を毎フレーム計算します。頂点シェーダーはその結果を GPU 上の同じバッファから読み取り、星や星雲を描きます。

![実行画面。金色の中心部から青い渦巻状の腕が広がる銀河](docs/galaxy.png)

## Visual Studio 2026 で実行する

1. Visual Studio Installer で「C++ によるデスクトップ開発」を選び、MSVC v145 と Windows SDK をインストールします。
2. [ComputeShaders.sln](ComputeShaders.sln) を開き、構成を `Release` または `Debug`、プラットフォームを `x64` にします。
3. **Ctrl + F5** でビルドして実行します。デバッガーを使う場合は **F5** を押します。

Windows 10 / 11 の x64 環境を想定しています。Direct3D 12 の機能レベル 11_0 以上を使える GPU を探し、見つからない場合は Windows のソフトウェアレンダラー WARP で実行します。WARP では描画に時間がかかる場合があります。

Visual Studio 2026 の開発者用 PowerShell からも、リポジトリ直下で次のように実行できます。

```powershell
msbuild .\ComputeShaders.sln /m /p:Configuration=Release /p:Platform=x64
.\x64\Release\ComputeShaders.exe
```

HLSL はビルド時に Windows SDK の FXC でコンパイルし、生成したバイトコードを実行ファイルに組み込みます。外部の画像素材や追加の NuGet パッケージは不要です。

## 操作

| 入力 | 動作 |
| --- | --- |
| マウスの左ボタンを押しながら左右にドラッグ | 銀河を回転 |
| マウスの左ボタンを押しながら上下にドラッグ | 円盤の傾きを変更 |
| マウスホイール | 拡大・縮小 |
| Space | 一時停止・再開。停止中も視点を変更できます |
| R | 時刻、視点、倍率を初期値に戻す |
| Esc | 終了 |

## 計算結果を描画に渡す仕組み

処理の起点は [Renderer.cpp](src/Renderer.cpp) の `Renderer::Draw` です。1 本の Direct キューで計算と描画を順に実行します。

1. **粒子を計算する**

   [GalaxyCS.hlsl](shaders/GalaxyCS.hlsl) は 1 グループ 256 スレッドで動きます。`Dispatch(1024, 1, 1)` で 262,144 スレッドを起動し、各スレッドが `SV_DispatchThreadID.x` と同じ番号の粒子を `RWStructuredBuffer<Particle>`（UAV、`u0`）に書き込みます。
2. **バッファを読み取り用に切り替える**

   リソースバリアで `UNORDERED_ACCESS` から `NON_PIXEL_SHADER_RESOURCE` へ遷移させます。計算結果は CPU にコピーせず、同じ GPU 仮想アドレスを `StructuredBuffer<Particle>`（SRV、`t0`）として頂点シェーダーに渡します。
3. **粒子の光を重ねる**

   `DrawInstanced(4, 262144, 0, 0)` を呼び、[ParticleVS.hlsl](shaders/ParticleVS.hlsl) で `SV_InstanceID` に対応する粒子を画面に向いた四角形に展開します。[ParticlePS.hlsl](shaders/ParticlePS.hlsl) が光の強さを求め、浮動小数点テクスチャに加算します。
4. **画面に表示する**

   [CompositePS.hlsl](shaders/CompositePS.hlsl) がテクスチャを読み、背景の星と合成します。明るさを画面に表示できる範囲に圧縮してバックバッファへ出力します。

[Common.hlsli](shaders/Common.hlsli) にある `Particle` は 1 個 32 バイト、全体で 8 MiB です。粒子番号から決めた軌道と時刻から位置を直接求めるため、任意の時刻の画像を 1 フレームで再現できます。星同士の重力計算は行いません。

### 試してみる

- [Renderer.h](src/Renderer.h) の `ParticleCount` を `65536` に変更すると、星の密度と描画負荷が下がります。
- [GalaxyCS.hlsl](shaders/GalaxyCS.hlsl) の `speed` や `warm`、`cool` を変えて再ビルドすると、回転速度や配色の変化を確認できます。
- 1 グループのスレッド数を変える場合は、HLSL の `numthreads` と C++ の `ThreadsPerGroup` を揃えてください。

## 画像の保存とテスト

`--capture` を指定するとウィンドウを表示せず、1280×720 の PNG を 1 枚保存して終了します。`--time` は開始時刻を秒で指定します。省略時は 0 秒です。

```powershell
Start-Process .\x64\Release\ComputeShaders.exe -ArgumentList '--capture galaxy.png --time 5' -Wait
```

ビルド済みの構成に対して [描画テスト](tests/Test-Render.ps1) を実行できます。0 秒と 5 秒の出力を比較し、画像サイズ、中心と背景の明るさ、時間による画素の変化を検査します。`-Warp` を付けると WARP を明示的に選択します。

```powershell
.\tests\Test-Render.ps1 -Configuration Release
.\tests\Test-Render.ps1 -Configuration Debug -Warp
```

Debug 構成では、利用可能な場合に Direct3D 12 デバッグレイヤーを有効にします。画像保存時にデバッグレイヤーの警告やエラーを検出すると、終了コード 1 を返します。
