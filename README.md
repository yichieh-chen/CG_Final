# 海上列車 Sea Train

電腦圖學 Final Project，合併 P3（雲霄飛車軌道）和 P4（水面）。

## 摘要

「海上列車」是一個漫畫風格的海上雲霄飛車射擊遊戲。火車沿著玩家設計的軌道繞行群島。玩家用車尾的機槍收集寶物、打海怪和飛魚，最後在暴風雨中迎戰會打斷軌道的海龍。軌道斷掉時，玩家要拖曳控制點把它接回去，所以 P3 的曲線編輯本身就是玩法的一部分。

程式使用 C++17 和 OpenGL 4.1 core，沒有沿用課程的 template。所有的模型、音效和音樂都由程式產生，唯一的外部素材是課程提供的水波高度圖。

![海龍在軌道旁邊打開漩渦](docs/images/whirlpool.jpg)

第一次使用時，建議依照這個順序：

1. 啟動程式，在標題畫面按 **T**。導覽會自動播放，依序展示每一個評分項目。
2. 按 **Enter** 玩一局。
3. 按 **Tab** 進入編輯模式（遊戲進行中要按兩次）。按 **K** 可以用滑鼠畫一條自己的軌道，按 **C** 可以在火車上貼貼紙。

文件：

- [使用手冊](docs/USER_MANUAL.md)：所有的操作、面板的每一個開關和各項功能的示範步驟
- [技術文件](docs/TECHNICAL.md)：第 1 節是評分項目對照表，之後說明每項技術的原理
- [架構說明](docs/ARCHITECTURE.md)：分層、類別、主迴圈和擴充的方法

## 編譯與執行

函式庫原始碼都在 repo 裡，不用另外安裝，也不用連網下載。

**Windows**：需要 Visual Studio 2022（含「使用 C++ 的桌面開發」）與 CMake 3.21 以上。

```
cmake --preset vs2022
cmake --build --preset vs2022-release
build\vs2022\Release\SeaTrain.exe
```

不想自己編譯時，可以從 GitHub Actions 的 `build` 執行結果下載 `SeaTrain-windows`，解壓縮後執行 `SeaTrain.exe`。程式沒有數位簽章，如果 Windows 顯示警告視窗，請按「其他資訊」，再按「仍要執行」。

也可以用 Visual Studio 開啟 `build/vs2022/SeaTrain.sln`，或直接用「開啟資料夾」。

**Linux**：需要 X11 與 OpenGL 的開發套件（Ubuntu：`xorg-dev libgl-dev`）。

```
cmake --preset release
cmake --build --preset release
./build/release/SeaTrain
```

### 啟動的方式

| 參數 | 作用 |
| --- | --- |
| （沒有參數） | 標題畫面 |
| `--tour` | 直接播放導覽 |
| `--play` | 直接開始遊戲 |
| `--edit` | 直接進入編輯模式 |
| `--screenshot out.png` | 模擬 2 秒，存成圖片後結束 |
| `--benchmark` | 量測每項效能技巧和三種畫質，寫入 `benchmark.txt`；在 Windows 上也可以連按兩下 `benchmark.bat` |

`SeaTrain --help` 會列出所有的參數，使用手冊有詳細的說明。

### 自動測試

```
ctest --test-dir build/release --output-on-failure
```

Windows 使用 `ctest --test-dir build/vs2022 -C Release --output-on-failure`。一共有 41 個測試，執行時都不會出現視窗。

## 製作影片

程式可以把導覽或遊戲錄成影片，不需要螢幕錄影軟體。模擬會等每一張圖片畫完才前進，所以慢的電腦也不會掉格，聲音和畫面一定同步。請先安裝 [ffmpeg](https://ffmpeg.org/)，它把圖片和聲音合成 MP4。

**Windows**：

```
build\vs2022\Release\SeaTrain.exe --tour --cut short --record build\video --mp4 build\video.mp4
```

**Linux**：

```
./build/release/SeaTrain --tour --cut short --record build/video --mp4 build/video.mp4
```

**GitHub Actions**：不想在自己的電腦錄影時，可以在 PR 加上 `video` 標籤，或在 Actions 頁面手動執行 `video`。20 台電腦會各錄一段，再接成一支短版導覽。完成後從執行結果下載 `SeaTrain.mp4`（每秒 60 張，約 530 MB）或 `SeaTrain-small.mp4`（每秒 30 張，不到 100 MB）。

影片是 1920×1080，每秒 60 張，格式是 H.264 和 AAC，可以直接上傳 YouTube。圖片和聲音會留在 `build/video`，短版需要約 8 GB 的空間。沒有加上 `--mp4` 時，程式最後會印出完整的 ffmpeg 指令，可以自己執行。

| 目的 | 參數 |
| --- | --- |
| 短版導覽，2 分 46 秒 | `--tour --cut short` |
| 完整導覽，大約 3 分鐘 | `--tour` |
| 電腦玩遊戲 2 分鐘 | `--play --seconds 120` |
| 比較小的影片，每秒 30 張 | `--size 1280 720 --fps 30` |
| 按 Ctrl+C 中斷以後繼續 | 同一個指令加上 `--continue` |
| 兩個程式同時分工 | 同一個指令執行兩次，分別加上 `--frames 0 4499` 和 `--frames 4500 99999`。超過最後一張的號碼會自動縮短。比較晚結束的程式會產生影片。 |
| 只重做聲音 | 同一個指令加上 `--sound-only` |

`--tour-shot` 把導覽的一個瞬間存成 1920×1080 的圖片。下面的指令存下第 2 站的第 7.6 秒。加上 `--no-ui` 時，圖片上沒有說明文字。

```
./build/release/SeaTrain --tour-shot 2 7.6 splines.png --no-ui
```

## 功能和驗證方式

下表列出主要的功能，以及我們如何確認它正確。完整的清單在技術文件第 1 節，自動測試的說明在第 25 節。

| 功能 | 如何確認它正確 |
| --- | --- |
| 弧長參數化 | `test_track` 檢查查表的誤差。`test_assets` 檢查火車在控制點間距很不平均的 `uneven_flat.txt` 上，速度變化小於 0.1；關閉時最高速度超過最低速度的 5 倍。 |
| 不會翻轉的座標框架 | 測試檢查每個軌道檔的上方向連續。在 `sea_loop.txt` 和 `corkscrew.txt` 上，從車上視角看不到突然的翻轉。 |
| 轉向架和多節車廂 | `test_train` 檢查每節車廂的兩個轉向架都在軌道上，而且直線距離固定。 |
| 重力模式 | `test_train` 檢查火車不會停在半路，而且速度不會超過下降高度所允許的上限。 |
| 三種水波 | 面板可以分別開關。`test_water` 檢查正弦波的高度，波動方程式的穩定條件在技術文件第 10 節推導。 |
| 反射、折射和焦散 | 面板可以分別開關，並和只有天空的版本比較。焦散由折射光線的面積比算出，丟石頭激起的漣漪會改變光紋。 |
| 自適應取樣 | `test_track` 檢查誤差。面板的 `Compare with even spacing` 用同樣數量的點和等距取樣比較，並顯示兩者的最大誤差。 |
| 用滑鼠畫軌道 | `test_sketch` 用心形、8 字形和亂畫的線測試，檢查彎道半徑、坡度和交叉處的淨空。`test_curve_fit` 檢查擬合的誤差。 |
| 火車上的貼紙 | `test_stickers` 檢查從車身裁切出來的網格蓋住貼紙的八成以上，而且貼圖座標正確、文字不會左右相反；再用滑鼠拖著貼紙經過火車，檢查它一直跟著滑鼠。 |
| 支架 | `test_supports` 檢查每個軌道檔，確認沒有支架伸進火車的空間。 |
| 隧道和會改變的地形 | `test_tunnel` 檢查所有軌道檔和隨機拖曳的軌道：岩層夠厚、洞口沒有縫隙，而且沒有東西伸進火車的空間。 |
| 反向運動學的觸手 | `test_ik` 用 1,000 個隨機目標檢查每一節的長度和角度上限。導覽的 ARMS THAT REACH 會畫出關節和目標。 |
| 海鷗群 | `test_flock` 在三條軌道上各模擬 100 秒，檢查海鷗不會穿過地形，而且受驚之後會重新聚集。 |
| Marching cubes 墨汁 | `test_marching_cubes` 檢查表面封閉，而且單獨一顆球的半徑正確。 |
| Loop subdivision | `Showcase` 並排顯示四個等級和三角形數。 |
| 效能技巧和畫質 | 面板可以分別開關 9 項技巧，`--benchmark` 會輸出比較表。`test_quality` 用模擬的負載檢查動態解析度不會來回跳動。 |
| 遊戲規則 | `test_round` 和 `test_boss_view` 用電腦玩家玩完整局，檢查可以獲勝，而且海龍留在畫面裡。 |
| 導覽 | `test_tour` 播放每一站，檢查結束後所有的開關都恢復原狀。 |

## 曲線的種類

| 曲線 | 連續性 | 是否通過控制點 |
| --- | --- | --- |
| `Linear` | $C^0$ | 是 |
| `Cardinal`（Catmull-Rom） | $C^1$ | 是 |
| `Cubic B-spline`（預設） | $C^2$ | 否 |
| `Interpolating` | $C^2$ | 是，先解方程組再使用 B-spline |

## 重要的技術細節

- **座標系統。** 上方向由控制點的方向內插，再移除切線方向的分量。內插的結果不可靠時，改用 parallel transport。見技術文件第 5 節。
- **弧長。** 用 Gauss 求積建立表格，再用 Newton 迭代由弧長求參數。見技術文件第 4 節。
- **車輪。** 前後的轉向架都在軌道上，並且獨立轉向。車廂的長度固定，不會在彎道伸縮。見技術文件第 6 節。

## 和課程範例不同的地方

- 沒有使用 template 的 FLTK 和固定管線，改用 GLFW、Dear ImGui 和自己寫的 shader。Template 原有的功能都已經重新實作。
- 軌道檔的格式和課程相同，可以直接載入課程的軌道。我們自己製作的軌道列在使用手冊第 7 節。

## 目錄

| 路徑 | 內容 |
| --- | --- |
| `src/` | 我們自己寫的程式 |
| `assets/` | Shader、水波貼圖和軌道檔 |
| `tests/` | 自動測試 |
| `third_party/` | 第三方函式庫，版本見 [third_party/README.md](third_party/README.md) |
| `docs/` | 使用手冊、技術文件（各有一份附圖的 PDF）和架構說明 |
| `Gallery/` | 遊戲截圖和說明文字 |
| `P3/`、`P4/`、`Final Project Grading.doc` | 老師給的規格、template 與評分表 |
