# 海上列車：架構規劃

火車沿軌道繞行群島，玩家控制車速與砲塔，收集寶物、打海怪，最後擋下 Boss。一局約 2 到 3 分鐘。軌道（P3）和水面（P4）都是玩法的一部分：子彈落水會激起真的水波，Boss 的大浪會打斷軌道，玩家要拖控制點接回去。

## 1. 技術選擇

| 項目 | 決定 | 理由 |
| --- | --- | --- |
| 語言 | C++17 | Visual Studio 2022 與 GCC 都完整支援 |
| 建置 | CMake 3.21 以上，Visual Studio 2022 x64 | 3.21 起支援 VS 2022 與 presets |
| 圖形 API | OpenGL 4.1 core，GLSL 410 | 已有 tessellation、instancing、float FBO，涵蓋所有規劃的效果，對教室電腦的要求也比 template 的 4.6 低 |
| 視窗、輸入 | GLFW 3.4 | P3 規格點名可用 GLFW；3.4 已推出多年，資料多 |
| 編輯介面 | Dear ImGui 1.92.9b | 按鈕、slider、即時調參數。不用 1.93，因為它剛改寫 ImDrawList 繪圖，準星和 HUD 會用到 |
| OpenGL 載入 | glad 2.0.8 | 只產生 4.1 core 加 debug 與 anisotropic 兩個 extension |
| 數學 | GLM 1.0.3 | 語法和 GLSL 一致 |
| 圖片 | stb_image 2.34、stb_image_write 1.19 | 單一標頭檔，取代 template 的整包 OpenCV |
| 音效 | miniaudio 0.11.26 | 單一檔案，取代 template 的 OpenAL 與 ALUT，不用附 DLL |

確切 commit 記在 [third_party/README.md](../third_party/README.md)。

**不沿用老師的 template。** 它使用 FLTK 1.3.5 和固定管線（`glBegin`、`glLightfv`、`GL_SELECT`），附的 `.lib` 只有 Windows 版。陰影、反射、描邊都需要可程式管線，混用兩套狀態容易出錯。規格允許換框架，但 template 原有的功能要自己補齊，清單在第 6 節的 M1。

**不加入的函式庫**：Assimp（模型都由程式生成，這正是建模分數的來源）、物理引擎（只需要球體碰撞和能量守恆）、JSON（軌道檔沿用老師的文字格式）。

> **需要向助教確認**：P3 規格寫明使用其他外部函式庫要先問。GLFW 已被點名允許，要問的是 Dear ImGui、GLM、glad、stb、miniaudio。GLM 和 glad 在 P4 template 裡就有。

## 2. 分層

上層可以用下層，下層不能反過來引用上層。

```
app/      視窗、主迴圈、輸入、模式切換
ui/       編輯面板、HUD                 game/    玩法規則、關卡流程
render/   每一個繪圖 pass、水面、粒子
world/    場景資料：軌道、火車、島嶼、敵人、砲彈
gfx/      OpenGL 物件包裝：Shader、Texture、Mesh、Framebuffer
core/     曲線、弧長表、物理、程式化建模（不含任何 OpenGL）
```

- `core/` 不碰 OpenGL，所以曲線和弧長可以單獨寫測試。
- `world/` 只放資料與更新邏輯，不知道自己怎麼被畫。反射、折射、陰影和主畫面因此能用同一份場景各畫一次。
- `game/` 是最容易改的一層。每個玩法實作同一個介面 `GameMode`（`onEnter`、`update`、`handleInput`、`drawHud`），只透過 `World` 影響場景。要換成「漣漪列車」之類的玩法時，只需新增一個 `GameMode` 和它的 shader 設定，軌道、水面、渲染都不動。

預計的檔案：

```
src/
  core/    Spline  ArcLengthTable  TrackFrame  TrainPhysics
           MeshData  Sweep  Subdivision  Terrain  LSystem  Rng
  gfx/     Shader  Texture  Mesh  Framebuffer  InstanceBuffer
  world/   World  Track  Train  Island  Enemy  Projectile  Pickup
  render/  Renderer  ShadowPass  WaterSim  WaterRenderer  CausticsPass
           ScenePass  ParticleSystem  PostProcess  Culling
  game/    GameMode  EditMode  SeaTrainMode  BossFight
  ui/      EditorPanel  Hud
  app/     App  Input  Camera  Audio
assets/    shaders/  textures/  tracks/  audio/
```

## 3. 關鍵設計

### 軌道與火車

- 封閉的均勻 cubic B-spline，C2 連續，優於要求的 C1。另外提供 linear 和 cardinal，方便 demo 時比較。
- 取樣後建立「弧長 → 參數」對照表，查表加內插。火車的位置一律用弧長 `s` 記錄。介面保留 arc-length 開關，讓助教看出差別。
- 座標框架以控制點的 `orient` 內插當作上方向，再對切線做正交化。這樣做 loop 時不會像範例解那樣翻轉。
- 每節車廂的前後輪各自落在軌道上，車身由兩個輪軸位置決定，因此急彎時車廂仍然相連，輪子會轉向。
- 重力模式使用能量守恆加摩擦力，鏈條段以等速拉上坡。最低速度有下限，避免卡在半路。
- 軌道檔沿用老師的格式：第一行是點數，每行 3 或 6 個數字。原有的範例檔可以直接讀。

### 水面

三種波各有用途，都能在面板上單獨開關：

| 來源 | 遊戲中的用途 | 作法 |
| --- | --- | --- |
| Sine waves | 大範圍的湧浪 | vertex shader 疊加多組波 |
| Height map | 近看的細碎波紋 | 播放 `HeightMap.zip` 的 200 張序列圖 |
| Wave equation | 砲彈、海怪、Boss 激起的水波 | 512×512 浮點貼圖，用 fragment shader 在兩張貼圖間交替計算 |

- 水波模擬固定 60 Hz，並限制 `c·dt/dx ≤ 1/√2`，否則會發散。邊界加阻尼，避免水波反彈。
- 高度由 GPU 計算，讀回 CPU 會卡頓。海怪和浮標的上下浮動因此只用 sine waves，在 CPU 用同一組參數重算。玩家看不出它們忽略了小漣漪。
- Boss 的大浪是 CPU 上的一條移動波前：它決定何時打斷軌道，同時把推力注入 GPU 水波。玩法判定不依賴讀回的貼圖。

### 一個 frame 的繪圖順序

1. 更新水波高度與法線
2. Caustics：把水面網格沿折射方向投影到海底，以面積變化算亮度
3. Shadow map
4. 反射：相機對水面鏡射，裁掉水面以下，半解析度
5. 折射：裁掉水面以上，畫海底並套用 caustics
6. 主場景：卡通上色，輸出 HDR 顏色、法線、深度
7. 水面：依 Fresnel 混合反射與折射，加上卡通化的高光與浪花邊緣
8. 粒子
9. 後處理：描邊、衝刺模糊、色調映射
10. HUD 與編輯面板

場景每個 frame 會畫 4 次（步驟 3 到 6），這是最大的效能壓力，所以 instancing 和視錐剔除在 M2 之後立刻加入。

### 選取控制點

Template 用的 `GL_SELECT` 在 core profile 已移除。改由滑鼠射出一條射線，在 CPU 上和控制點的包圍球求交。同一段程式也給砲塔瞄準用。

## 4. 評分對應

分數範圍取自 `Final Project Grading.doc`，實際給分由助教決定。

| 評分項目 | 分數 | 我們的功能 | 階段 |
| --- | --- | --- | --- |
| Basic Spline system | 15 | 第 6 節 M1 全部 | M1 |
| Water Surface | 15 | 第 6 節 M2 全部 | M2 |
| Make it a game | 5–25 | 收集、海怪、Boss 三段流程，計分與勝負 | M3、M5 |
| Really cool shaders | 5–15 | 海怪溶解、衝刺模糊、浪花邊緣、熱氣扭曲 | M4 |
| Hack rendering、效能 | 5–25 | Instancing、視錐剔除、LOD、半解析度反射，面板顯示開關前後的 draw call 與 FPS | M4 |
| NPR | 10–20 | 分階上色、螢幕空間描邊、陰影網點 | M4 |
| Very Advanced Texturing | 5–25 | 岩石 normal map、車燈投影貼圖、地形 triplanar 混合 | M4 |
| Parametric Instancing | 5–20 | 用參數生成燈塔、軌道支架、礁石 | M4 |
| Sweep Objects | 5–15 | 鐵軌、隧道、海怪觸手 | M1、M4 |
| Subdivision | 5–15 | 海怪從低模做 Loop subdivision，可切換層級 | M4 |
| Other Modeling | 5–35 | 噪聲地形島嶼、L-system 棕櫚樹、曲線自適應取樣 | M4 |
| Animation | 5–55 | 蒸汽、水花、爆炸粒子；重力車速、多節車廂；觸手動畫；乘客下坡舉手 | M3、M4 |
| Something cool | 5–20 | 大浪打斷軌道，即時拖控制點接回 | M5 |
| Artistic | 5–25 | 黃昏海面、統一色盤、開場運鏡 | M4、M6 |

面板上每個加分功能都要有開關，方便 demo 和錄影時證明它真的有作用。

## 5. 操作

| 模式 | 操作 |
| --- | --- |
| 編輯 | 左鍵拖控制點，按住 Ctrl 改高度；右鍵旋轉視角、滾輪縮放；面板可新增、刪除、存檔、讀檔 |
| 遊戲 | 滑鼠瞄準、左鍵機槍連發；W、S 加減速；Shift 衝刺；空白鍵暫停 |
| 共用 | 1 環繞視角、2 俯視、3 車上視角；Tab 切換編輯與遊戲；F1 顯示或隱藏面板 |

ImGui 預設字型沒有中文，介面先用英文。若要中文，需另外附一個可散布的中文字型。

## 6. 開發順序

每個階段結束都要能執行、能 demo。先拿穩基本分，再做加分。

目前狀態：M0 到 M5 的功能都已完成，第二輪又補強了動畫、建模和編輯器，正在進行 M6。實際完成的項目以[技術文件](TECHNICAL.md)第 20 節為準。

- **M0 骨架**：視窗、主迴圈、ImGui、函式庫版本、Windows 自動編譯。
- **M1 軌道系統**：三種視角；控制點新增、拖曳、刪除、旋轉、存讀檔；B-spline 軌道與枕木；火車、播放與手動前後移動；車速 slider；arc-length 開關；燈光、海底與島嶼地面、簡單場景物件。
- **M2 水面**：三種波；skybox 反射折射；場景反射折射；caustics。**到這裡基本 30 分的功能齊全。**
- **M3 可玩的小版本**：砲塔、砲彈落水起波、寶物、一種海怪、計分與結束畫面、音效。
- **M4 畫面與建模加分**：依第 4 節逐項加入，先做 NPR、instancing 和粒子，因為它們最影響整體觀感。
- **M5 Boss 戰**：大浪、斷軌與修復。
- **M6 繳交**：使用說明、技術文件、3 張截圖、1.5 到 3 分鐘影片、執行檔、自製軌道檔。缺任何一項整份 0 分，所以要留足時間。

時間不夠時，依序捨棄：M5 的 Boss 戰、M4 尚未開始的項目。M1、M2、M6 不能捨棄。

## 7. 風險

| 風險 | 對策 |
| --- | --- |
| 助教不接受某個函式庫 | ImGui 只出現在 `ui/` 和 `app/`，miniaudio 只出現在 `app/Audio`，可以單獨替換 |
| 教室電腦的顯示卡或驅動太舊 | M1 完成後就帶到教室執行一次，不要等到最後 |
| 每個 frame 畫 4 次場景太慢 | 反射半解析度、視錐剔除；最差可關閉折射中的小物件 |
| 斷軌重接的判定難做 | 斷掉的是固定一段弧長，玩家只要把發亮的控制點拖進目標範圍 |
