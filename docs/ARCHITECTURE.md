# 海上列車架構說明

本文件說明程式的分層、每個類別的工作、主迴圈和資料的流向，適合要閱讀或修改原始碼的人。演算法的原理請看[技術文件](TECHNICAL.md)，操作方式請看[使用手冊](USER_MANUAL.md)。

程式大約有 68,000 行 C++、3,300 行 GLSL，另外有 54 個自動測試。

## 1. 使用的工具和函式庫

| 項目 | 選擇 | 理由 |
| --- | --- | --- |
| 語言 | C++17 | Visual Studio 2022 和 GCC 都完整支援。 |
| 建置 | CMake 3.21 以上 | 從 3.21 開始支援 Visual Studio 2022。`CMakePresets.json` 有 `vs2022` 和 `release` 兩組設定。 |
| 圖形 API | OpenGL 4.1 core、GLSL 410 | 需要的功能都有：instancing、浮點貼圖和計時查詢。對電腦的要求比較低。 |
| 視窗、輸入 | GLFW 3.4 | 課程規格允許使用。 |
| 編輯介面 | Dear ImGui 1.92.9b | 按鈕、滑桿和 2D 繪圖。遊戲介面也用它的繪圖函式。 |
| OpenGL 載入 | glad 2.0.8 | 只產生 4.1 core 和用到的 extension。 |
| 數學 | GLM 1.0.3 | 語法和 GLSL 相同。 |
| 圖片 | stb_image、stb_image_write | 讀取水波圖片，寫出截圖。 |
| 聲音輸出 | miniaudio 0.11.26 | 只負責把樣本送到音效卡。聲音由程式自己合成。 |

確切的版本記在 [third_party/README.md](../third_party/README.md)。

沒有沿用課程的 template。它使用 FLTK 和固定管線，而陰影、反射和描邊都需要 shader。Template 原有的功能都已經重新實作。

## 2. 分層

上層可以使用下層，下層不能使用上層。

```
app/              視窗、主迴圈、輸入、鏡頭、導覽、錄影、聲音輸出
ui/      game/    編輯面板和畫軌道      遊戲規則、海龍、遊戲介面
         park/    戰役「失落的樂園」：地圖、遊樂設施、路上的遊戲、最後的決戰
render/           每一個繪圖 pass、水面、天空、粒子、天氣效果
world/            場景資料：軌道、火車、島嶼、天氣、船、海鷗
gfx/              OpenGL 物件的包裝
core/             不含 OpenGL 的演算法、模型和聲音合成
```

這個分法有三個好處：

- `core/`、`world/` 和 `game/` 裡的規則不使用 OpenGL，所以測試不需要開啟視窗。
- `world/` 不知道自己如何被繪製，所以陰影、反射、折射和主畫面可以使用同一份場景。
- 換一種玩法時，只需要新增一個 `GameMode`，軌道、水面和繪圖都不用改。

`park/` 和 `game/` 在同一層，互相使用。`SeaTrainMode` 擁有 `ParkMode`，玩家進入樂園以後就把更新、畫面和輸入交給它。`park/` 使用 `game/` 的地形、海龍、機槍和介面的繪圖函式。

## 3. 檔案和類別

### `src/core`：演算法、模型和聲音合成

| 檔案 | 內容 |
| --- | --- |
| `Frame.h` | 曲線上的正交框架。 |
| `MeshData`、`ModelKit` | CPU 端的三角網格，以及組合模型用的基本零件。 |
| `Sweep`、`Subdivision`、`LSystem.h`、`MarchingCubes` | 四種建模方法。 |
| `Models*.cpp` | 所有的模型：火車、島嶼、植物、隧道、海怪和海龍、海鷗、飛魚、船、道具、漩渦的心臟。 |
| `IkChain` | 反向運動學（FABRIK）。 |
| `StickerArt` | 內建的貼紙圖案，以及把使用者的圖片縮小成貼紙。 |
| `Frustum`、`Picking` | 視錐剔除，滑鼠射線和拖曳。 |
| `Noise`、`Rng.h` | 雜訊和亂數。亂數在每一種電腦上都有相同的結果。 |
| `Synth*.cpp` | 聲音合成：音效、音樂、遊戲音效和天氣。 |
| `Ticker.h` | 不論每一步多長，都以 1/60 秒計數。 |
| `Assets`、`Platform` | 尋找 `assets` 資料夾，以及 Windows 專用的處理。 |

### `src/gfx`：OpenGL 物件

`Shader`（可以用 `#include` 組合檔案）、`Texture`、`Mesh`（包含 instancing）和 `Framebuffer`。每個類別擁有一個 OpenGL 物件，解構時自動釋放。

### `src/world`：場景資料

| 檔案 | 內容 |
| --- | --- |
| `World` | 整個場景：軌道、火車、島嶼、天氣、船、海鷗、墨汁和遊戲放進來的物件（`Prop`）。 |
| `Track`、`TrackHistory` | 曲線、弧長、座標框架和取樣；復原和重做。 |
| `Train`、`TrainParts` | 火車的移動和重力；車輪、連桿和乘客手臂的姿勢。 |
| `TrackMesh`、`TrackSupports` | 鐵軌、枕木和支架的網格。 |
| `Earthworks` | 路塹、隧道和鯨骨拱門的位置。 |
| `SketchLoop`、`CurveFit`、`SketchTrack` | 把手繪的線變成軌道的三個步驟。 |
| `Stickers` | 火車上的貼紙：位置、從車身裁切出來的網格和存檔。 |
| `Weather` | 天氣、風、雨量和閃電的時間。 |
| `Boats`、`Flock` | 船和浮標；海鷗群。 |

### `src/render`：繪圖

| 檔案 | 內容 |
| --- | --- |
| `RenderTypes.h` | 各個 pass 共用的資料：`FrameContext`、`PassView`、`RenderItem` 和 `RenderBudget`。 |
| `WorldRenderer` | 把 `World` 轉成繪圖清單，並決定 LOD 和 instancing。軌道改變時重建網格。 |
| `SceneRenderer` | 繪製清單：主畫面、反射、折射和陰影貼圖。 |
| `Water`、`WaterSim`、`HeightMapSequence`、`IndexGrid`、`FocusArea` | 水面、波動方程式、高度圖、網格分塊，以及焦散和近處陰影的範圍。 |
| `Sky`、`LightBeam`、`Storm` | 天空、燈塔的光束、雨和閃電。 |
| `ParticleSystem` | 煙、水花、火花和碎片。 |
| `PostProcess` | 描邊、光暈、衝刺效果、FXAA、放大和 dithering。 |
| `ArtStyle` | 四種畫風。數值對應 shader 的 `uStyle`。 |
| `Quality` | 三種畫質、動態解析度，以及第一次啟動時的量測。 |
| `PerformanceTricks`、`GpuTimer` | 9 個技巧的開關，以及每個 pass 的計時。 |
| `Showcase`、`SampleMarks` | 編輯模式的展示台，以及鐵軌的取樣點。 |
| `StickerBook` | 所有貼紙的貼圖，包含使用者放進 `my_stickers` 的圖片。 |

### `src/game`：遊戲

規則和畫面分開。左欄只有規則，不繪圖也不播放聲音；右欄把規則的狀態變成畫面。

| 規則 | 畫面 | 內容 |
| --- | --- | --- |
| `SeaTrainRules`、`Waves`、`Difficulty.h` | `SeaTrainMode`、`SeaTrainHud` | 三幕的流程、計分、敵人出現的順序和難度。`SeaTrainMode` 是 `GameMode` 的實作。 |
| `BossLogic` | `BossFight`、`BossFace`、`Tentacle` | 海龍的位置、攻擊和階段；表情和觸手。 |
| `InkBombs` | `BombView`、`InkDrops` | 墨汁炸彈的落點、飛行和命中。 |
| `Vortex` | `VortexView` | 漩渦的位置、拉力和心臟。 |
| `FlyingFish` | `FishView` | 飛魚群。 |
| `Bonuses` | `BonusView` | 三種道具。 |
| `Hints`、`Rank`、`BestScores`、`Settings` | `HintPlate`、`SettingsPage` | 提示、評等、最高分和設定。 |
| `Terrain`、`Turret` | | 島嶼的高度，機槍的彈道和角度限制。 |
| `ChaseCamera` | | 機槍後方的鏡頭。 |
| `AimBot` | | 電腦玩家，用於測試、導覽和錄影。 |
| | `HudCanvas` | 遊戲介面共用的文字、長條和按鈕。 |

### `src/park`：失落的樂園

| 檔案 | 內容 |
| --- | --- |
| `ParkMode`、`ParkPages` | 戰役的流程：短片、地圖、路上、設施、決戰和結尾。愛心、星星、分數、鏡頭和畫面的顏色也在這裡。`ParkPages.cpp` 繪製地圖、回合的卡片和結果。`ParkMode` 是 `GameMode` 的實作。 |
| `Attraction` | 所有設施共用的介面，以及設施會用到的資料：`Input`、`Fx`、`Stage`、`Shot` 和 `Round`。 |
| `Rockets`、`PirateShip`、`FerrisWheel`、`Coaster`、`GhostHouse`、`InkCircle`、`Dragon` | 七個設施，各是一個 `.cpp`，沒有自己的標頭檔。外面只看得到 `Attraction.h` 的 `makeRockets()` 等函式。 |
| `Route` | 每個設施的位置和方向，以及 `RoutePlanner`：規劃經過這些設施的鐵軌。 |
| `Journey` | 開到下一個設施的路。火車在路上收集墨水，墨水裝滿時，下一個設施多一顆愛心。 |
| `Sights` | 沿路的廢墟和拱門。火車經過時恢復顏色。 |
| `Opening` | 戰役開始前的短片。 |
| `LastBattle`、`Rescue` | 最後的決戰，使用 `game/` 的 `SeaTrainRules` 和 `BossFight`；已經恢復的設施輪流來幫忙。 |
| `Solid` | 碰撞用的方塊。畫面上真的碰到時才算受傷。 |

每個設施有三個回合，名稱就是畫面上的文字。玩法和原理請看[技術文件](TECHNICAL.md)第 27 節。

| `RideId` | `--park` 的名稱 | 三個回合 |
| --- | --- | --- |
| `Rockets` | `rockets` | CHAIN SALVO、WHAT'S INSIDE?、THE BIG ONE |
| `PirateShip` | `ship` | HEAVE HO!、ALL HANDS ON DECK、SHIP AWAY! |
| `FerrisWheel` | `wheel` | RAINING PASSENGERS、WRONG COLOUR!、RUNAWAY WHEEL |
| `Coaster` | `coaster` | NO BRAKEMAN!、LOW BRIDGE!、LEAP OF FAITH! |
| `GhostHouse` | `ghosts` | LIGHTS OUT、DON'T BLINK、THE HOST |
| `InkCircle` | `circle` | ROUND UP、DRAW THE LINE、LIVING PICTURE |
| `Dragon` | `dragon` | WAKE IT UP、IT DRINKS THE LIGHT、THE WHOLE PARK |

### `src/ui`：編輯介面

`EditorPanel`（面板的所有開關）、`TrackOverlay`（俯視視角的軌道線和編號）、`SketchTool`（用滑鼠畫軌道）、`StickerTool`（在火車上貼貼紙）、`ComicStyle`（字型和顏色）。

### `src/app`：應用程式

| 檔案 | 內容 |
| --- | --- |
| `App` | 視窗、主迴圈、輸入和模式切換。擁有所有其他的物件。 |
| `FramePacer` | 決定每一張畫面前進多少時間。 |
| `Camera`、`AimPointer` | 編輯模式的三種視角；遊戲中的準星位置。 |
| `Tour`、`TourStops`、`TourCaption` | 導覽的播放、每一站的內容和字幕。 |
| `Recorder` | 把畫面和聲音存成檔案，再呼叫 ffmpeg。 |
| `Audio`、`Mixer`、`SoundTable` | 聲音的入口、混音，以及每種聲音的音量表。 |
| `Benchmark` | 量測的鏡頭路徑和報表。 |
| `WindowIcon` | 視窗的圖示。 |
| `KeyGuard` | 避免 Windows 的輸入法和「相黏鍵」視窗攔截遊戲的按鍵。 |

### `assets`

| 資料夾 | 內容 |
| --- | --- |
| `assets/shaders` | 51 個 shader 檔案。`.vert` 和 `.frag` 是完整的 shader，`.glsl` 是共用的函式，例如 `style.glsl`（上色）、`realistic.glsl`（寫實的光照）、`drawn.glsl`（色鉛筆和浮世繪的筆觸）、`sky.glsl`（天空）、`water_surface.glsl`（波浪）、`water_wall.glsl`（大浪）、`whirlpool.glsl`（漩渦）、`beam.glsl`（光束）和 `wind.glsl`（風）。 |
| `assets/textures/waves` | 課程提供的 200 張水波高度圖。 |
| `assets/tracks` | 軌道檔。 |

## 4. 主迴圈

`App::run` 讓每一張畫面前進同樣的時間：

```
處理視窗事件
量測距離上一張畫面多久，由 FramePacer 決定要前進多少
執行 App::update，每一步最多 1/60 秒
App::render 繪製一張畫面
```

螢幕更換畫面的間隔很固定，程式量到的時間卻有誤差，而且通常不是 1/60 秒的整數倍。如果每一步都固定是 1/60 秒，有些畫面會停住，有些會一次跳兩步，眼睛會覺得頓。所以 `FramePacer` 使用最近 16 次間隔的平均：

| 螢幕或電腦 | 每一張畫面 |
| --- | --- |
| 58 到 62 Hz | 剛好一步，1/60 秒。 |
| 更快的螢幕，例如 144 Hz | 一步，長度等於畫面的間隔。 |
| 電腦太慢，每秒不到 60 張 | 兩步以上，每一步最多 1/60 秒。 |
| 每秒不到 10 張 | 最多前進 0.1 秒，遊戲會變慢，但不會越補越慢。 |

截圖、錄影、效能量測和自動測試固定使用 1/60 秒，所以每次的結果都相同。

更新的程式都使用傳入的時間，不假設步長。兩種工作例外，由 `Ticker` 決定何時執行，每秒固定 60 次：漣漪的波動方程式需要相同的步長；持續噴出的粒子不能因為螢幕比較快而變多。

`App::update` 處理導覽，再呼叫 `App::simulate`。`simulate` 依照目前的模式選擇：

| 模式 | 更新的內容 |
| --- | --- |
| 編輯模式（`updateEditMode`） | 火車、海鷗、船、水面、粒子和展示台。 |
| 標題和遊戲（`updatePlayMode`） | `SeaTrainMode::update`，再由它更新規則、海龍和火車。 |

天氣、鏡頭和聲音在兩種模式都會更新。

進入樂園以後，`SeaTrainMode::update` 只呼叫 `ParkMode::update`。`ParkMode` 用 `Phase` 記錄目前的階段：

```
Opening                      短片，每次啟動後第一次從標題畫面進入時自動播放
Map                          選擇設施，規劃鐵軌
Travel                       在路上收集墨水
Card、Ride                   回合的卡片和回合，重複三次
Restored 或 Lost             恢復顏色，或失去所有的愛心（決戰時是失去火車或海龍逃走）
HandOver、Battle、Finale     海龍的設施之後：上火車、決戰、結尾
```

樂園有兩種時間。`ParkMode::timeScale` 決定世界的快慢，用於慢動作和打擊時的停頓。`App` 用它放慢火車、水面和粒子，鏡頭和介面仍然使用玩家的時間。

導覽不是另一種模式。`Tour` 站在外面，依照時間表移動鏡頭、改變開關，並在需要時請電腦玩家開始遊戲。開始前的狀態都會保存，結束後恢復。

## 5. 一個 frame 的繪圖順序

`App::renderScene` 依序執行：

```
WorldRenderer::build          產生繪圖清單
Sky::update                   天空 cubemap 的一面
Storm::updateShelter          下雨時，記錄哪裡有遮蔽
Water::catchUp                漣漪的模擬
SceneRenderer::renderShadowMap   太陽和車頭燈的陰影
Water::prepare                高度圖、焦散、反射影像、折射影像
SceneRenderer::draw、Sky::draw   主畫面的場景和天空
Water::draw                   水面
PostProcess::beginParticles   描邊
LightBeam、Storm、ParticleSystem   光束、雨和閃電、粒子
PostProcess::finish           光暈、衝刺、tone mapping、FXAA、放大、dithering
```

最後由 `App::drawUi` 用視窗的解析度畫上面板或遊戲介面。

所有的 pass 使用同一個 `FrameContext`，裡面有鏡頭、太陽、時間、天氣、畫面大小和畫質。Pass 之間沒有其他隱藏的狀態。

## 6. 重要的設計

**一份繪圖清單。** `WorldRenderer` 每個 frame 只產生一份 `RenderList`。每個項目包含網格、材質和 instance 的矩陣。每個 pass 再依自己的視錐剔除。

**規則送出事件。** `SeaTrainRules` 和 `BossLogic` 不直接產生煙、水花或聲音，只記錄發生了什麼事。`SeaTrainMode` 和 `BossFight` 讀取事件，再產生效果。測試可以直接檢查事件。

**設施只透過 `Fx` 產生效果。** 遊樂設施用 `Fx` 產生慢動作、震動、粒子、聲音、分數和傷害。`ParkMode` 的 `LiveFx` 執行這些效果。`Fx` 本身的函式都是空的，所以測試不用視窗就能玩完一個設施。

**每個設施有自己的電腦玩家。** `Attraction::autoplay` 看著和玩家相同的畫面，回傳這一步的輸入。測試和錄影都使用它。

**顏色是一份圓形的清單。** 樂園的畫面沒有顏色，只有 `PageLook::spots` 的圓形裡有。恢復的設施、火車和它走過的路各加入一些圓形。天空另外由 `PageLook::skyInk` 決定，恢復的設施越多，有顏色的範圍越高。Shader 不需要知道遊戲的規則。

**GPU 的結果不讀回 CPU。** 讀回資料會讓 CPU 等待 GPU。正弦波在 CPU 上用同一組參數再算一次，讓船和寶箱浮在水面上。大浪的位置也由 CPU 計算，再告訴 shader。

**每個效果都有開關。** 開關是普通的設定值，例如 `WaterSettings`、`PostSettings` 和 `WorldViewSettings`。編輯面板和導覽改變的是同一組值，所以導覽看到的就是面板的效果。

**畫質不改變開關。** `RenderBudget` 決定解析度和取樣數，和使用者的開關分開保存。

**軌道改變時才重建。** `Track` 有一個版本號碼（`revision`）。鐵軌、支架、地形、隧道和船的航線，只在號碼改變時重新計算。

## 7. 執行緒

| 執行緒 | 工作 |
| --- | --- |
| 主執行緒 | 輸入、模擬、繪圖。所有的 OpenGL 呼叫都在這裡。 |
| 音效執行緒 | 混音。透過沒有鎖的佇列（`SoundCommandQueue`）接收指令，不等待也不配置記憶體。 |
| 載入執行緒 | 啟動時合成音效和音樂，並解壓縮水波圖片。標題畫面的音樂最先完成。 |
| 規劃執行緒 | 玩家在樂園的地圖上選擇設施時，規劃鐵軌。完成後由主執行緒接手。 |
| 錄影執行緒 | 把畫面壓縮成 JPG 或 PNG 並寫入檔案。 |

## 8. 如何擴充

| 目的 | 作法 |
| --- | --- |
| 增加導覽的一站 | 在 `src/app/TourStops.cpp` 寫一個回傳 `Stop` 的函式，再放進檔案最後的 `stops()`。`tests/test_tour.cpp` 會檢查長度和字幕。 |
| 增加一個提示 | 在 `src/game/Hints.h` 的 `Kind` 加入名稱，在 `lesson()` 加入文字，在 `notice()` 決定什麼時候算是學會了，再由 `SeaTrainMode` 決定什麼時候需要它。 |
| 增加一種聲音 | 寫一個合成函式，再到 `Sound` 和 `SoundTable.cpp` 各加一行。 |
| 增加一個設定 | 在 `Settings` 加入數值，並在 `Settings.cpp`（檔案）和 `SettingsPage.cpp`（畫面）各加一行。 |
| 增加一種模型 | 在 `Models.h` 宣告函式，在 `World.h` 的 `ModelId` 加入名稱，再到 `WorldRenderer.cpp` 建立它的網格。 |
| 增加一種玩法 | 實作 `GameMode` 的 `enter`、`leave`、`update` 和 `drawHud`。 |
| 增加一個遊樂設施 | 見下方的「增加一個遊樂設施」。 |
| 增加或更換一個回合 | 見下方的「增加或更換一個回合」。 |
| 增加一個測試 | 新增 `tests/test_名稱.cpp`，CMake 會自動加入。 |

### 增加一個遊樂設施

1. 新增 `src/park/名稱.cpp`，在裡面實作 `Attraction`，並在 `Attraction.h` 宣告 `make名稱()`。CMake 會自動加入新的檔案。
2. 在 `Attraction.h` 的 `RideId` 加入名稱。它要放在 `Dragon` 前面，因為 `kRides` 只計算海龍以外的設施。再把 `kRides` 和 `kStops` 各加 1，並在 `Attraction.cpp` 的 `makeRide()` 加入一行。
3. 修改下列檔案。其中有些表格依照 `RideId` 的順序排列，新的項目要放在相同的位置。少一項時編譯器不一定會發現。

| 檔案 | 要加入的內容 |
| --- | --- |
| `Route.cpp` | `kPads`（位置）、`kFacing`（面對鐵軌的方向）、`kHeights`（高度）。 |
| `Rescue.cpp` | `kCries`、`kDeeds`、`kFrom`，以及 `start()` 的順序、`begin()` 和 `arrive()` 的效果。這是設施在決戰中的支援。 |
| `Dragon.cpp` | 第三回合中，每個設施幫忙的方式，包括 `begin()` 裡的出場順序，以及 `nameOf()`、`callOf()` 和 `colorOf()`。 |
| `ParkPages.cpp` | 地圖上的文字 `/ 6 RIDES` 和結尾的 `OF 21 STARS`。 |
| `src/main.cpp` | `--park` 的名稱 `kNames` 和說明文字。 |

4. 新增 `tests/test_park_名稱.cpp`。`tests/park_player.h` 的 `playRide()` 會用 `autoplay` 玩完三個回合，`tests/park_clip.h` 檢查模型是否互相穿過。`test_park_route` 和 `test_park_battle` 會自動測試新的設施。

實作 `Attraction` 時要注意：

- 位置都以 `Stage::pad` 為準。原點在海面上，+Z 朝向鐵軌，設施可以使用周圍大約 28 單位的範圍。
- `addBuilding()` 的 `restored` 從 0（灰色、靜止的廢墟）到 1（發亮、會動）。建築要少於 30 個 `Prop`，因為它一直都在畫面裡。
- `update()` 收到的 `dt` 已經包含慢動作。
- `end()` 要把改變過的東西還給 `World`。輸了或中途離開時也會呼叫它。

### 增加或更換一個回合

每個設施固定有三個回合。更換其中一個時，只需要修改那個設施的檔案和它的測試：

1. 在 `rounds()` 修改名稱和一行說明。回合開始前的卡片會顯示它們。
2. 在 `begin()` 依照 `round` 準備新的回合，在 `update()` 加入規則。完成後 `over()` 要回傳 `true`。
3. 在 `shot()`、`addActors()` 和 `drawHud()` 加入鏡頭、角色和介面。
4. 用 `stage.pick(簡單, 普通, 困難, 地獄)` 設定每種難度的數值；省略地獄時，它和困難相同。
5. 在 `quality()` 計入這個回合的表現。它決定星星的數量。
6. 在 `autoplay()` 加入新的玩法，否則測試無法過關。

如果要有第四個回合，`Attraction::rounds()` 的陣列大小是所有設施共用的，所以每個設施都要增加一個回合。`ParkMode::updateRide()`、`ParkPages.cpp` 的回合圓點和 `tests/park_player.h` 也固定使用 3，要一起修改。

## 9. 建置和測試

`CMakeLists.txt` 把 `main.cpp` 以外的程式編成函式庫 `seatrain_lib`，主程式和每個測試都連結它。Windows 使用靜態的執行階段函式庫，所以執行檔可以直接複製到其他電腦。

GitHub Actions（`.github/workflows/build.yml`）在 Windows 上建置 Debug 和 Release、執行測試、實際啟動程式並儲存圖片，最後上傳可以執行的 `SeaTrain-windows`。每個測試的內容列在[技術文件](TECHNICAL.md)第 25 節。
