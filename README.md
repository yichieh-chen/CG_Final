# 海上列車 Sea Train

電腦圖學 Final Project，合併 P3（雲霄飛車軌道）和 P4（水面）。

## 摘要

「海上列車」是一個卡通風格的海上雲霄飛車射擊遊戲。火車沿著玩家設計的軌道繞行群島。玩家用車尾的機槍收集寶物、打海怪，最後迎戰會打斷軌道的海龍。軌道斷掉時，玩家要拖曳控制點把它接回去，所以 P3 的曲線編輯本身就是玩法的一部分。

程式使用 C++17 和 OpenGL 4.1 core，沒有沿用課程的 template。所有的模型、音效和音樂都由程式產生，唯一的外部素材是課程提供的水波高度圖。

程式啟動時是標題畫面。按 Enter 開始遊戲，按 Tab 進入編輯模式，可以設計軌道、駕駛火車並調整水面。

- [使用手冊](docs/USER_MANUAL.md)：操作方式和各項功能的示範步驟
- [技術文件](docs/TECHNICAL.md)：每項技術的原理和評分項目對照表
- [架構規劃](docs/ARCHITECTURE.md)：分層、設計決定和開發順序

## 編譯與執行

函式庫原始碼都在 repo 裡，不用另外安裝，也不用連網下載。

**Windows**：需要 Visual Studio 2022（含「使用 C++ 的桌面開發」）與 CMake 3.21 以上。

```
cmake --preset vs2022
cmake --build --preset vs2022-release
build\vs2022\Release\SeaTrain.exe
```

不想自己編譯時，可以從 GitHub Actions 的 `build` 執行結果下載 `SeaTrain-windows`，解壓縮後執行 `SeaTrain.exe`。

也可以用 Visual Studio 開啟 `build/vs2022/SeaTrain.sln`，或直接用「開啟資料夾」。

**Linux**：需要 X11 與 OpenGL 的開發套件（Ubuntu：`xorg-dev libgl-dev`）。

```
cmake --preset release
cmake --build --preset release
./build/release/SeaTrain
```

加上 `--screenshot out.png` 會模擬 2 秒、存成圖片後結束。其他參數見使用手冊。

執行自動測試：`ctest --test-dir build/release --output-on-failure`（Windows 是 `ctest --test-dir build/vs2022 -C Release --output-on-failure`）。

## 製作影片

程式可以把導覽錄成影片，不需要螢幕錄影軟體。模擬會等每一張圖片畫完才前進，所以慢的電腦也不會掉格，聲音和畫面一定同步。請先安裝 [ffmpeg](https://ffmpeg.org/)，它把圖片和聲音合成 MP4。

**Windows**：

```
build\vs2022\Release\SeaTrain.exe --tour --cut short --record build\video --mp4 build\video.mp4
```

**Linux**：

```
./build/release/SeaTrain --tour --cut short --record build/video --mp4 build/video.mp4
```

影片是 1920x1080，每秒 60 張，格式是 H.264 和 AAC，可以直接上傳 YouTube。圖片和聲音會留在 `build/video`，短版需要約 6 GB 的空間。沒有加上 `--mp4` 時，程式最後會印出完整的 ffmpeg 指令，可以自己執行。

| 目的 | 參數 |
| --- | --- |
| 短版導覽，1 分 52 秒 | `--tour --cut short` |
| 完整導覽，2 分 50 秒 | `--tour` |
| 電腦玩遊戲 2 分鐘 | `--play --seconds 120` |
| 比較小的影片，每秒 30 張 | `--size 1280 720 --fps 30` |
| 按 Ctrl+C 中斷以後繼續 | 同一個指令加上 `--continue` |
| 兩個程式同時分工 | 同一個指令執行兩次，分別加上 `--frames 0 3365` 和 `--frames 3366 6731`。比較晚結束的程式會產生影片。 |
| 只重做聲音 | 同一個指令加上 `--sound-only` |

`--tour-shot` 把導覽的一個瞬間存成 1920x1080 的圖片。下面的指令存下第 16 站的第 4.55 秒。加上 `--no-ui` 時，圖片上沒有說明文字。

```
./build/release/SeaTrain --tour-shot 16 4.55 storm.png --no-ui
```

`SeaTrain --help` 會列出所有的參數。

## 功能和驗證方式

下表列出主要的功能，以及我們如何確認它正確。完整的清單在技術文件第 20 節，自動測試的說明在第 21 節。

| 功能 | 如何確認它正確 |
| --- | --- |
| 弧長參數化 | `test_track` 檢查查表的誤差。`test_assets` 檢查火車在控制點間距很不平均的 `uneven_flat.txt` 上，速度變化小於 0.1；關閉時最高速度超過最低速度的 5 倍。 |
| 不會翻轉的座標框架 | 測試檢查每個軌道檔的上方向連續。在 `sea_loop.txt` 和 `corkscrew.txt` 上，從車上視角看不到突然的翻轉。 |
| 轉向架和多節車廂 | `test_train` 檢查每節車廂的兩個轉向架都在軌道上，而且直線距離固定。 |
| 重力模式 | `test_train` 檢查火車不會停在半路，而且速度不會超過下降高度所允許的上限。 |
| 三種水波 | 面板可以分別開關。`test_water` 檢查正弦波的高度，波動方程式的穩定條件在技術文件第 8 節推導。 |
| 反射、折射和焦散 | 面板可以分別開關，並和只有天空的版本比較。焦散由折射光線的面積比算出，丟石頭激起的漣漪會改變光紋。 |
| 隧道和會改變的地形 | `test_tunnel` 檢查所有軌道檔和隨機拖曳的軌道：岩層夠厚、洞口沒有縫隙，而且沒有東西伸進火車的空間。 |
| 反向運動學的觸手 | `test_ik` 用 1,000 個隨機目標檢查每一節的長度和角度上限。 |
| 海鷗群 | `test_flock` 在三條軌道上各模擬 100 秒，檢查海鷗不會穿過地形，而且受驚之後會重新聚集。 |
| Marching cubes 墨汁 | `test_marching_cubes` 檢查表面封閉，而且單獨一顆球的半徑正確。 |
| Loop subdivision | `Showcase` 並排顯示四個等級和三角形數。 |
| 效能技巧 | 面板可以分別開關 9 項技巧，`--benchmark` 會輸出比較表。 |
| 遊戲規則 | `test_round` 和 `test_boss_view` 用電腦玩家玩完整局，檢查可以獲勝，而且 Boss 大多在前方。 |

## 曲線的種類

| 曲線 | 連續性 | 是否通過控制點 |
| --- | --- | --- |
| `Linear` | $C^0$ | 是 |
| `Cardinal`（Catmull-Rom） | $C^1$ | 是 |
| `Cubic B-spline`（預設） | $C^2$ | 否 |
| `Interpolating` | $C^2$ | 是，先解方程組再使用 B-spline |

## 重要的技術細節

- **座標系統。** 上方向由控制點的方向內插，再移除切線方向的分量。內插的結果不可靠時，改用 parallel transport。見技術文件第 4 節。
- **弧長。** 用 Gauss 求積建立表格，再用 Newton 迭代由弧長求參數。見技術文件第 3 節。
- **車輪。** 前後的轉向架都在軌道上，並且獨立轉向。車廂的長度固定，不會在彎道伸縮。見技術文件第 5 節。

## 和課程範例不同的地方

- 沒有使用 template 的 FLTK 和固定管線，改用 GLFW、Dear ImGui 和自己寫的 shader。Template 原有的功能都已經重新實作。
- 軌道檔的格式和課程相同，可以直接載入課程的軌道。我們自己製作的軌道列在使用手冊第 4 節。

## 目錄

| 路徑 | 內容 |
| --- | --- |
| `src/` | 我們自己寫的程式 |
| `assets/` | Shader、水波貼圖和軌道檔 |
| `tests/` | 自動測試 |
| `third_party/` | 第三方函式庫，版本見 [third_party/README.md](third_party/README.md) |
| `docs/` | 使用手冊、技術文件（各有一份附圖的 PDF）和架構規劃 |
| `Gallery/` | 遊戲截圖和說明文字 |
| `P3/`、`P4/`、`Final Project Grading.doc` | 老師給的規格、template 與評分表 |
