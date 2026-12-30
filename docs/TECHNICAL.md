# 海上列車技術文件

本文件說明「海上列車」的演算法、繪圖流程和評分項目的對應位置。操作方式請看[使用手冊](USER_MANUAL.md)，程式的分層和類別請看[架構說明](ARCHITECTURE.md)。

程式使用 C++17、OpenGL 4.1 core 和 GLSL 410。沒有沿用課程的 template，也沒有載入任何外部的 3D 模型；所有模型和聲音都由程式產生。唯一的外部素材是課程提供的 200 張水波高度圖。第三方函式庫的版本記在 [third_party/README.md](../third_party/README.md)。

世界座標是右手系，+Y 向上。水面是 $y=0$，海底是 $y=-18$。

![啟動時的群島和軌道](images/world.jpg)

## 1. 評分項目對照表

最快的確認方式是播放導覽：啟動程式，在標題畫面按 **T**。空白鍵跳到下一站，左方向鍵回到上一站，P 停住畫面。

表格的「在哪裡看」先寫導覽的站名（大寫英文），再寫編輯模式的開關。按 Tab 就能進入編輯模式（遊戲進行中要按兩次）。最後一欄是本文件說明原理的章節。

「失落的樂園」不在導覽裡。它的項目寫的是啟動參數，例如 `SeaTrain --park battle`；也可以在標題畫面按 P 進入，在地圖上選擇設施。

### 基本軌道系統（Basic Spline System）

| 評分項目 | 我們做了什麼 | 在哪裡看 | 程式位置 | 說明 |
| --- | --- | --- | --- | --- |
| User Interface with top-down view | 正投影俯視視角，顯示軌道線、方向和控制點編號 | FOUR KINDS OF SPLINES；按 2 | `src/app/Camera.cpp`、`src/ui/TrackOverlay.cpp` | 20 |
| User Interface with train view | 車上視角 | ROCK WITH DEPTH；按 3 | `src/app/Camera.cpp`、`Train::riderFrame` | 6 |
| Add, move, and remove control points | 滑鼠拖曳、面板按鈕和座標輸入，可以復原和重做 | FOUR KINDS OF SPLINES；拖曳紅色球，按 N、Delete、Ctrl+Z | `src/ui/EditorPanel.cpp`、`src/core/Picking.cpp`、`src/world/TrackHistory.cpp` | 20 |
| Save and load the control points | 課程的文字格式 | 按 `Save` 和 `Load` | `Track::load`、`Track::save` | |
| A track with C1/G1 | 四種曲線：$C^0$、$C^1$ 和兩種 $C^2$ | FOUR KINDS OF SPLINES；`Curve` | `src/world/Track.cpp` | 3 |
| Have a train | 火車頭、客車、守車和獨立的轉向架 | WHEELS AND GRAVITY；空白鍵、`Cars` | `src/world/Train.cpp`、`src/core/ModelsTrain.cpp` | 6 |
| Have ground | 五座島和海底 | GUIDED TOUR；直接觀察 | `src/core/ModelsIsland.cpp` | 16 |
| Slider to control the speed of the train | `Speed`，範圍 0 到 60 | 拖曳 `Speed` | `src/ui/EditorPanel.cpp` | |
| Arc-Length Parameterization | Gauss 求積、查表和 Newton 迭代 | EVEN SPEED BY ARC LENGTH；載入 `uneven_flat.txt`，切換 `Arc length` | `Track::paramAt` | 4 |

### 水面（Water Surface）

| 評分項目 | 我們做了什麼 | 在哪裡看 | 程式位置 | 說明 |
| --- | --- | --- | --- | --- |
| Height maps | 200 張動畫高度圖 | THREE KINDS OF WAVES；`Height map` | `src/render/HeightMapSequence.cpp` | 10 |
| Sine waves | 6 個方向的正弦波 | THREE KINDS OF WAVES；`Sine waves` | `water_surface.glsl` | 10 |
| Wave equation | 512×512 的 GPU 模擬，丟石頭會產生漣漪 | THREE KINDS OF WAVES；`Wave equation`，點選海面 | `src/render/WaterSim.cpp`、`ripple_step.frag` | 10 |
| Sky mapping refraction and reflection | 天空 cubemap | REFLECTION AND REFRACTION 的開頭；關閉 `Scene reflection` 和 `Scene refraction` | `src/render/Sky.cpp`、`water.frag` | 11 |
| Multi-passed scenic refraction and reflection | 反射 pass 和折射 pass | REFLECTION AND REFRACTION；開啟同樣兩個項目 | `src/render/Water.cpp`、`water.frag` | 11 |
| Caustics effect | 折射網格的面積比，畫成亮線網紋 | REFLECTION AND REFRACTION；`Caustics` | `caustics.vert`、`caustics.frag`、`scene.frag` | 11 |
| 其他：大浪 | 會前傾、碎裂並打斷軌道的浪牆 | THE TRACK BREAKS | `water_wall.glsl` | 10 |
| 其他：漩渦 | 海面凹成漏斗，泡沫旋轉 | A HOLE IN THE SEA；`Showcase` 的 `Open a whirlpool` | `whirlpool.glsl`、`whirlpool_color.glsl` | 10 |

### 進階項目：繪圖（Rendering techniques）

| 評分項目 | 我們做了什麼 | 在哪裡看 | 程式位置 | 說明 |
| --- | --- | --- | --- | --- |
| Really cool shaders 1 | 漫畫風格的水面、泡沫、反光和漩渦 | THREE KINDS OF WAVES；看海面和岸邊 | `water.frag`、`whirlpool_color.glsl` | 10 |
| Really cool shaders 2 | 像素碎裂 | PIXELS, INK AND GLOW；`Shatter`、`Dissolve` | `scene.glsl`、`scene.frag` | 15 |
| Really cool shaders 3 | 三種衝刺效果 | DRAWN LIKE A COMIC；按住 Shift，切換 `Dash effect` | `post_final.frag` | 12 |
| Really cool shaders 4 | 會改變天氣的天空和流動的雲 | PIXELS, INK AND GLOW、FROM DUSK TO STORM；`Sunset`、`Dusk`、`Storm` | `sky.glsl` | 12 |
| Really cool shaders 5 | 燈塔的體積光束 | FROM DUSK TO STORM；`Dusk`、`Lighthouse beams` | `beam.glsl`、`beam.frag` | 14 |
| Really cool shaders 6 | 準星周圍的網點開口 | 在遊戲中把準星移到自己的車廂上 | `style.glsl`、`scene.frag` | 12 |
| Really cool shaders 7 | 寫實的海、天空和材質（PBR） | `Style` 選 `Realistic` | `realistic.glsl`、`water.frag` | 12 |
| Really cool shaders 8 | 沒有顏色的漫畫頁：紙、網點和墨色，顏色從一圈一圈的墨水中回來 | `--park`；讓火車出發，看火車經過的海面 | `post_page.frag`、`ParkMode::updateLook` | 27 |
| Really cool shaders 9 | 只有一圈燈光的黑夜，以及只有黑、紙色和紅色的衝擊畫面 | `--park ghosts`；`--park battle` 的最後一擊 | `post_final.frag` | 27 |
| Hack rendering and performance tricks 1 | Instancing | SAME PICTURE, LESS WORK；`Instancing` | `src/gfx/Mesh.cpp` | 24 |
| Hack rendering 2 | 視錐剔除 | 同上；`Frustum culling` | `src/core/Frustum.cpp`、`SceneRenderer::draw` | 24 |
| Hack rendering 3 | 靜態陰影快取 | 同上；`Cached static shadows` | `src/render/SceneRenderer.cpp` | 24 |
| Hack rendering 4 | 棕櫚樹的 LOD 和鐵軌的自適應取樣 | 同上；`Level of detail`、`Adaptive rails` | `WorldRenderer::updateDetail`、`Track::sampleAdaptive` | 8、24 |
| Hack rendering 5 | 水面分塊剔除、略過深水、半解析度反射、焦散降頻 | 同上；四個同名的開關 | `src/render/IndexGrid.cpp`、`src/render/Water.cpp`、`src/render/SceneRenderer.cpp` | 24 |
| Hack rendering 6 | 三種畫質、動態解析度、GPU 計時和自動量測 | 同上；`Quality`、`Dynamic resolution`、`--benchmark` | `src/render/Quality.cpp`、`src/render/GpuTimer.cpp`、`src/app/Benchmark.cpp` | 24 |
| Non-photorealistic rendering 1 | 分階上色和邊光 | DRAWN LIKE A COMIC；`Flat bands` | `style.glsl` | 12 |
| Non-photorealistic rendering 2 | 陰影網點 | DRAWN LIKE A COMIC；`Halftone dots` | `style.glsl` | 12 |
| Non-photorealistic rendering 3 | 螢幕空間描邊 | DRAWN LIKE A COMIC；`Ink outline`、`Line width` | `post_outline.frag` | 12 |
| Non-photorealistic rendering 4 | 色鉛筆畫風：分層的筆觸和抖動的輪廓 | `Style` 選 `Coloured pencil` | `drawn.glsl` | 12 |
| Non-photorealistic rendering 5 | 浮世繪畫風：普魯士藍、少量色版、木紋和紙紋 | `Style` 選 `Woodblock print` | `drawn.glsl`、`style.glsl`、`sky.glsl` | 12 |
| Very Advanced Texturing 1 | 隧道岩壁的視差遮蔽貼圖和石縫的陰影 | ROCK WITH DEPTH；`Parallax rock` | `scene.frag`、`src/render/SceneRenderer.cpp` | 13 |
| Very Advanced Texturing 2 | 程式產生的 normal map，用 triplanar mapping 貼在岩石上 | ROCK WITH DEPTH；`Rock normal map`；靠近海邊的岩石 | `scene.frag`、`src/render/SceneRenderer.cpp` | 13 |
| Very Advanced Texturing 3 | 投影貼圖車頭燈 | ROCK WITH DEPTH；`Headlight` | `scene.frag`、`src/render/SceneRenderer.cpp` | 13 |
| Very Advanced Texturing 4 | 在 vertex shader 讀取高度貼圖 | THREE KINDS OF WAVES；點選海面，看漣漪改變水面的形狀 | `water.vert`、`water_surface.glsl` | 10 |
| Very Advanced Texturing 5 | 貼紙：把任何圖片投影到車身上，沿著曲面彎曲 | 按 C，把貼紙拖到火車上 | `src/world/Stickers.cpp`、`scene.frag` | 13 |

### 進階項目：建模（Modeling techniques）

| 評分項目 | 我們做了什麼 | 在哪裡看 | 程式位置 | 說明 |
| --- | --- | --- | --- | --- |
| Parametric Instancing 1 | 參數化的島、燈塔、棕櫚樹和岩石：場景有 5 座島、2 座燈塔、8 種樹和 6 種岩石 | ONE RULE, MANY SHAPES；AN ISLAND FROM NUMBERS | `src/core/ModelsNature.cpp`、`src/core/ModelsIsland.cpp` | 16 |
| Parametric Instancing 2 | 依照軌道和地形排列的鯨骨拱門 | SWEPT ALONG THE CURVE；載入 `three_tunnels.txt`，比較六個洞口 | `src/core/ModelsTunnel.cpp`、`src/world/Earthworks.cpp` | 8 |
| Sweep Objects | 鐵軌、枕木、隧道、肋骨和觸手 | SWEPT ALONG THE CURVE；拖曳控制點，看網格重建 | `src/core/Sweep.cpp`、`src/world/TrackMesh.cpp`、`src/core/ModelsTunnel.cpp`、`src/game/Tentacle.cpp` | 8 |
| Subdivision | Loop subdivision，0 到 3 級 | SUBDIVISION STEP BY STEP；`Compare levels 0 to 3`、`Wireframe` | `src/core/Subdivision.cpp` | 16 |
| Other Modeling Methods 1 | L-system 棕櫚樹 | AN ISLAND FROM NUMBERS | `src/core/LSystem.h`、`src/core/ModelsNature.cpp` | 16 |
| Other Modeling Methods 2 | Metaball 和 marching cubes 的墨汁 | PIXELS, INK AND GLOW；`Spit ink bombs` | `src/core/MarchingCubes.cpp`、`src/game/InkDrops.cpp` | 16 |
| Other Modeling Methods 3 | 會依照軌道改變的地形 | 載入 `archipelago.txt`，拖曳島上的控制點，看山和隧道更新 | `src/core/ModelsIsland.cpp`、`src/world/Earthworks.cpp` | 8 |
| Other Modeling Methods 4 | 自適應取樣 | SWEPT ALONG THE CURVE；`Show rail samples`、`Compare with even spacing` | `Track::sampleAdaptive`、`src/render/SampleMarks.cpp` | 8 |
| Other Modeling Methods 5 | 手繪線條的曲線擬合 | DRAW YOUR OWN TRACK；按 K | `src/world/CurveFit.cpp`、`src/world/SketchTrack.cpp` | 9 |
| Other Modeling Methods 6 | 會避開軌道的支架 | 載入 `spiral.txt` | `src/world/TrackSupports.cpp` | 8 |
| Other Modeling Methods 7 | 依照玩家選的設施規劃鐵路，經過每一站，並避開其他設施 | `--park`；在地圖上點選一到三個設施 | `src/park/Route.cpp` | 27 |

### 進階項目：動畫（Animation Techniques）

| 評分項目 | 我們做了什麼 | 在哪裡看 | 程式位置 | 說明 |
| --- | --- | --- | --- | --- |
| Particle system 1 | 蒸汽和爆炸的卡通煙團 | FLOCK AND PARTICLES；看煙囪 | `src/render/ParticleSystem.cpp`、`particle.frag` | 17 |
| Particle system 2 | 會激起漣漪的水花 | FLOCK AND PARTICLES；點選海面 | `src/render/ParticleSystem.cpp`、`src/render/WaterSim.cpp` | 17 |
| Particle system 3 | 火花和方形碎片 | PIXELS, INK AND GLOW；`Shatter` | `src/render/ParticleSystem.cpp` | 17 |
| Particle system 4 | 700 條雨絲，屋頂和軌道下方不會淋雨 | FROM DUSK TO STORM；`Storm`、`Rain` | `src/render/Storm.cpp`、`rain.vert` | 14 |
| Technique 1 | 反向運動學的觸手（FABRIK） | ARMS THAT REACH | `src/core/IkChain.cpp`、`src/game/Tentacle.cpp` | 18 |
| Technique 2 | 能量守恆的重力模式 | WHEELS AND GRAVITY；載入 `big_drop.txt`，開啟 `Gravity` | `Train::advanceByPhysics` | 7 |
| Technique 3 | 多節車廂、轉向架、車輪、連桿和乘客舉手 | WHEELS AND GRAVITY；把 `Speed` 調到 5，靠近火車頭 | `src/world/Train.cpp`、`src/world/TrainParts.cpp` | 6 |
| Technique 4 | 海鷗群（boids） | FLOCK AND PARTICLES；點選海鷗下方的海面 | `src/world/Flock.cpp`、`src/core/ModelsGull.cpp` | 18 |
| Technique 5 | 海龍的表情：眼睛、眼皮、眉毛和下巴 | 海龍戰；`Showcase` 的 `Boss head` | `src/game/BossFace.cpp` | 18 |
| Technique 6 | 飛魚群：水下的路徑、跳躍和攻擊 | DEFEND THE TRAIN | `src/game/FlyingFish.cpp` | 18 |
| Technique 7 | 隨風擺動的棕櫚樹和旗子 | FROM DUSK TO STORM；`Wind` | `wind.glsl` | 14 |
| Technique 8 | 慢動作和瞬間停格，只影響遊戲世界，不影響鏡頭和介面 | `--park rockets`；第一回合依序點擊弱點 | `src/park/ParkMode.cpp`、`App::updatePlayMode` | 27 |
| Technique 9 | 離開鐵軌飛行和翻轉的車廂 | `--park coaster` 的第三回合 LEAP OF FAITH! | `src/park/Coaster.cpp` | 27 |

### 進階項目：其他

| 評分項目 | 我們做了什麼 | 在哪裡看 | 程式位置 | 說明 |
| --- | --- | --- | --- | --- |
| Something cool 1 | 用滑鼠畫一條線，線會變成軌道 | DRAW YOUR OWN TRACK；按 K | `src/ui/SketchTool.cpp`、`src/world/SketchTrack.cpp` | 9 |
| Something cool 2 | 大浪打斷軌道，玩家拖曳控制點修復 | THE TRACK BREAKS | `src/game/BossFight.cpp`、`src/game/BossLogic.cpp` | 19 |
| Something cool 3 | 從黃昏到暴風雨：雨、閃電和延遲的雷聲 | FROM DUSK TO STORM；`Storm`、`Strike now` | `src/world/Weather.cpp`、`src/render/Storm.cpp` | 14 |
| Something cool 4 | 漩渦會拉住火車 | A HOLE IN THE SEA；`Open a whirlpool`；海龍戰的第三階段 | `src/game/Vortex.cpp`、`src/game/VortexView.cpp` | 10、19 |
| Something cool 5 | 自動播放的導覽，每一站會自己切換開關 | 在標題畫面按 T | `src/app/Tour.cpp`、`src/app/TourStops.cpp` | 21 |
| Something cool 6 | 程式合成的音樂和音效，有混音和限制器 | 進行遊戲 | `src/core/Synth*.cpp`、`src/app/Mixer.cpp` | 22 |
| Something cool 7 | 不會翻轉的座標框架，一鍵插入垂直迴圈 | 載入 `sea_loop.txt`；`Insert loop` | `Track::rebuildUps`、`Track::insertLoop` | 3、5 |
| Something cool 8 | 用滑鼠替火車貼貼紙，也可以用自己的圖片 | 按 C；把 PNG 或 JPG 檔案拖進視窗 | `src/ui/StickerTool.cpp`、`src/render/StickerBook.cpp` | 13 |
| Something cool 9 | 時間停住時，用滑鼠在海面畫圈，畫出的圈變成漩渦 | `--park circle` 的第一回合 ROUND UP | `src/park/InkCircle.cpp` | 27 |
| Something cool 10 | 修好的設施在最後一戰幫忙攻擊和防守 | `--park battle`；量表滿了以後按空白鍵 | `src/park/Rescue.cpp`、`src/park/LastBattle.cpp` | 27 |
| Artistic points 1 | 統一的色盤，三種天氣 | GUIDED TOUR、FROM DUSK TO STORM | `style.glsl`、`sky.glsl` | 12 |
| Artistic points 2 | 漫畫的線條、網點和速度線 | DRAWN LIKE A COMIC | `post_outline.frag`、`style.glsl` | 12 |
| Artistic points 3 | 自製的火車、海龍、海怪、飛魚和船 | GUIDED TOUR；`Showcase` | `src/core/Models*.cpp` | 16 |
| Artistic points 4 | 漫畫風格的標題、介面和導覽字幕 | 標題畫面 | `src/ui/ComicStyle.cpp`、`src/game/HudCanvas.cpp` | |
| Artistic points 5 | 約 32 秒的開場動畫，由遊戲引擎即時演出 | `--park intro`，或地圖上的 `STORY` | `src/park/Opening.cpp` | 27 |
| Make it a game 1 | 三幕、三種難度、海龍的三個階段、飛魚、道具、連擊、評等、提示和最高分 | DEFEND THE TRAIN；按 Enter 開始遊戲 | `src/game` | 19 |
| Make it a game 2 | 戰役「失落的樂園」：地圖、六個設施和海龍的城堡各有三個回合、設施之間的四種路程，以及最後一戰 | 標題畫面按 P；`--park` | `src/park` | 27 |

### 影片的時間表

交件的影片是漫畫書風格的介紹影片，長 2 分 58 秒，有中文說明。畫面都用 `--record` 從程式錄下，再排成漫畫的分鏡格。英文標題和上面表格的站名、設施名稱相同。

| 時間 | 標題 | 評分項目 | 看什麼 |
| --- | --- | --- | --- |
| 0:00 | （開場） | Artistic Points | 樂園的顏色被墨龍喝光，接著是標題 |
| 0:12 | FOUR KINDS OF SPLINES | Basic Spline System | 俯視視角，加入和拖曳控制點，四種曲線 |
| 0:18 | DRAW YOUR OWN TRACK | Something cool、Other Modeling Methods | 用滑鼠畫一條線，線變成軌道 |
| 0:23 | EVEN SPEED BY ARC LENGTH | Basic Spline System | 弧長參數化關閉和開啟時的速度 |
| 0:28 | WHEELS AND GRAVITY | Basic Spline System、Animation Techniques | 車輪和轉向架、重力、乘客舉手、車上視角 |
| 0:34 | THREE KINDS OF WAVES | Water Surface | 正弦波、高度圖、波動方程式 |
| 0:39 | REFLECTION AND REFRACTION | Water Surface | 反射、折射、焦散 |
| 0:44 | A HOLE IN THE SEA | Water Surface、Something cool | 漩渦 |
| 0:48 | DRAWN LIKE A COMIC | Non-Photorealistic Rendering、Really cool shaders | 分階上色、網點、描邊、速度線 |
| 0:53 | FOUR ART STYLES | Non-Photorealistic Rendering | 漫畫、寫實、色鉛筆、浮世繪 |
| 0:58 | ROCK WITH DEPTH | Very Advanced Texturing | 投影車頭燈、normal map、視差遮蔽 |
| 1:03 | PIXELS AND INK | Really cool shaders、Other Modeling Methods | 像素碎裂、融合的墨汁 |
| 1:06 | SAME PICTURE, LESS WORK | Hack Rendering and Performance Tricks | 逐一開啟九種技巧，draw call 變少 |
| 1:12 | MODELS MADE BY CODE | Sweep Objects、Parametric Instancing、Subdivision、Other Modeling Methods | 四格同時播放：掃掠、參數化、L-system、Loop 細分 |
| 1:17 | EVERYTHING MOVES | Animation Techniques、Something cool | 四格同時播放：海鷗群和粒子、暴風雨、反向運動學的觸手、貼紙 |
| 1:23 | DEFEND THE TRAIN | Make it a game、Something cool | 海怪和飛魚；大浪打斷軌道，玩家把控制點拖回來 |
| 1:28 | THE LOST PARK | Make it a game、Other Modeling Methods | 在地圖上選設施，程式規劃鐵路 |
| 1:37 | ROCKET RANGE | Make it a game、Animation Techniques | 慢動作和依序點擊弱點 |
| 1:46 | PIRATE SHIP | Make it a game | 盪船、擋砲彈、把船丟出去 |
| 1:54 | FERRIS WHEEL | Make it a game | 接住客人、轉動摩天輪 |
| 2:03 | RUNAWAY COASTER | Make it a game、Animation Techniques | 閃避機關、飛出軌道做特技 |
| 2:12 | GHOST HOUSE | Make it a game、Really cool shaders | 只有一圈燈光的黑夜 |
| 2:21 | INK CIRCLE | Make it a game、Something cool | 在海面畫圈和畫牆 |
| 2:30 | THE DRAGON | Make it a game | 海龍城堡的三個回合 |
| 2:38 | THE LAST TRAIN | Make it a game、Something cool | 最後一戰，修好的設施幫忙攻擊 |
| 2:49 | THE PARK IS OPEN! | Artistic Points | 顏色回到樂園 |
| 2:54 | （結尾） | Artistic Points | 結尾 |

程式內建的導覽是另一種看法：短版（`--tour --cut short`）可以直接錄成影片，不包含戰役「失落的樂園」。

## 2. 程式結構

| 資料夾 | 內容 |
| --- | --- |
| `src/core` | 不依賴 OpenGL 的演算法：掃掠、細分、L-system、marching cubes、反向運動學、聲音合成和程式化模型。 |
| `src/gfx` | OpenGL 物件的包裝：Shader、Texture、Mesh、Framebuffer。 |
| `src/world` | 場景狀態：軌道、火車、支架、島嶼、天氣、船和海鷗。 |
| `src/render` | 各個繪圖 pass、水面、天空、粒子、天氣效果和後處理。 |
| `src/game` | 遊戲規則、海怪、飛魚、海龍、道具和遊戲介面。 |
| `src/park` | 戰役「失落的樂園」：設施、鐵路的規劃、路程、開場動畫和最後一戰。 |
| `src/ui`、`src/app` | 編輯面板、視窗、主迴圈、鏡頭、導覽、錄影和混音。 |

`src/world` 不知道自己如何被繪製。`WorldRenderer` 每個 frame 把場景轉成一份繪圖清單（`RenderList`），陰影、反射、折射和主畫面都使用同一份清單。

每一張畫面前進同樣的時間，也就是最近 16 次畫面間隔的平均，所以在 60 Hz 和 144 Hz 的螢幕上都不會停頓。每一步最多 1/60 秒，畫面太慢時會執行好幾步，但每個 frame 最多前進 0.1 秒，避免越補越慢。截圖和錄影固定使用 1/60 秒。

每個類別的說明在[架構說明](ARCHITECTURE.md)。

## 3. 軌道曲線

程式位置：`src/world/Track.cpp`。

軌道是封閉曲線，有 $n$ 個控制點 $P_0,\dots,P_{n-1}$，至少 4 個。參數 $u\in[0,n)$，整數部分 $i$ 選出曲線段，小數部分是 $t$：

$$
C(u)=\begin{bmatrix}t^3&t^2&t&1\end{bmatrix} M \begin{bmatrix}P_{i-1}\\P_i\\P_{i+1}\\P_{i+2}\end{bmatrix}
$$

索引對 $n$ 取餘數，所以曲線一定封閉。面板提供四種曲線，其中三種的矩陣如下，第四種使用 B-spline 的矩陣，但先換掉控制點。

**Linear**，連續性為 $C^0$：

$$
M=\begin{bmatrix}0&0&0&0\\0&0&0&0\\0&-1&1&0\\0&1&0&0\end{bmatrix}
$$

**Cardinal**，tension 使用 Catmull-Rom 的 $\tfrac12$。曲線通過控制點，連續性為 $C^1$：

$$
M=\frac12\begin{bmatrix}-1&3&-3&1\\2&-5&4&-1\\-1&0&1&0\\0&2&0&0\end{bmatrix}
$$

**均勻 cubic B-spline**，這是預設的曲線。曲線逼近控制點，連續性為 $C^2$：

$$
M=\frac16\begin{bmatrix}-1&3&-3&1\\3&-6&3&0\\-3&0&3&0\\1&4&1&0\end{bmatrix}
$$

**Interpolating**，通過所有控制點的 $C^2$ 曲線。均勻 cubic B-spline 在節點的位置是 $\tfrac16(W_{i-1}+4W_i+W_{i+1})$。要讓曲線通過 $P_i$，就解下列週期性方程組，求出 B-spline 的控制點 $W_i$：

$$
W_{i-1}+4W_i+W_{i+1}=6P_i,\qquad i=0,\dots,n-1
$$

這個矩陣除了三條對角線，左下和右上的角落也各有一個 1，所以不能直接使用 Thomas 演算法。程式把矩陣寫成 $A=T+uv^{\mathsf T}$，其中 $u=(-4,0,\dots,0,1)^{\mathsf T}$、$v=(1,0,\dots,0,-\tfrac14)^{\mathsf T}$，$T$ 是三對角矩陣。先用 Thomas 演算法解 $Ty=6P$ 和 $Tq=u$，再用 Sherman-Morrison 公式合併：

$$
W=y-\frac{v^{\mathsf T}y}{1+v^{\mathsf T}q}\,q
$$

計算量是 $O(n)$。上方向使用相同的方法求解。解出 $W$ 之後，後面的程式和 B-spline 完全相同。

程式直接計算每個矩陣乘開後的權重。切線使用權重對 $t$ 的導數。如果控制點重疊，使導數接近零，程式會改用附近兩點的連線方向。

我們自製的 `sea_loop.txt`、`corkscrew.txt` 和 `big_drop.txt` 先設計曲線要通過的點 $Q_i$，再解週期性的線性方程組 $\tfrac16(P_{i-1}+4P_i+P_{i+1})=Q_i$，求出 B-spline 的控制點。所以曲線會精確通過設計的位置。

### 插入垂直迴圈

程式位置：`Track::insertLoop`。

取選取點和下一點中間的位置 $B$。切線投影到水平面得到前進方向 $f$，側向 $s$ 朝向彎道內側，$y$ 是世界的上方向。迴圈半徑是 $r=16$，圓心是 $C=B+r\,y$。程式加入 9 個控制點，第 $k$ 點的角度是 $\theta_k=k\pi/4$：

$$
o_k=\sin\theta_k\,f-\cos\theta_k\,y,\qquad P_k=C+r'\,o_k+11\left(\tfrac k8-\tfrac12\right)s,\qquad U_k=-o_k
$$

上方向 $U_k$ 朝向圓心，所以火車在頂點時上下顛倒。側移 11 單位可以避免進入和離開的軌道重疊。B-spline 會縮進控制點的內側，八等分的圓會縮小成 $\tfrac{4+2\cos45^\circ}{6}\approx0.902$ 倍，所以 B-spline 使用 $r'=r/0.902$，其他曲線使用 $r'=r$。

## 4. 弧長參數化

程式位置：`Track::rebuild`、`Track::paramAt`、`Track::arcLengthAt`。

曲線長度是 $s(u)=\int_0^u\lVert C'(v)\rVert\,dv$，沒有簡單的解析解，所以使用數值方法：

1. 把每一段曲線分成 64 小格。每格用三點 Gauss 求積計算長度，再累加成表格。三點的位置是中點和中點 $\pm\sqrt{3/5}\,h$，權重是 $\tfrac89,\tfrac59,\tfrac59$，其中 $h$ 是半格的寬度。
2. 由弧長查參數時，先用二分搜尋找到所在的小格，再用線性內插取得初始值。
3. 接著執行 4 次 Newton 迭代：$u\leftarrow u-\dfrac{s(u)-s^*}{\lVert C'(u)\rVert}$。如果結果超出目前的區間，就改用區間中點，因此一定收斂。

開啟弧長參數化時，火車每步前進 $\Delta s=v\,\Delta t$。關閉時，火車每步前進 $\Delta u=v\,\Delta t\cdot n/L$，其中 $L$ 是軌道總長。兩種方式繞一圈的時間相同，但是關閉時速度和 $\lVert C'(u)\rVert$ 成正比。

以自製的 `uneven_flat.txt` 測試，`Speed` 設成 25。開啟弧長時，速度的變化小於 0.1；關閉時，最高速度超過最低速度的 5 倍。這項檢查寫在 `tests/test_assets.cpp`。

## 5. 座標框架

程式位置：`Track::rebuildUps`、`makeFrame`。

每個位置都有一個正交的框架：切線 $T$、上方向 $U$ 和側向 $R$。上方向的來源是控制點的上方向，使用和位置相同的權重內插，再移除切線方向的分量：

$$
U=\frac{U_0-(U_0\cdot T)T}{\lVert U_0-(U_0\cdot T)T\rVert},\qquad R=\frac{U\times T}{\lVert U\times T\rVert}
$$

如果固定使用世界的 Y 軸當作上方向，軌道變成垂直時就會失效，通過迴圈頂點時還會翻轉。我們的做法可以處理這兩種情況，因為迴圈的控制點本身帶有正確的上方向。

使用者拖動控制點之後，內插的上方向可能和切線幾乎平行，或突然跳動。程式會把下列位置標記為不可靠：

- 垂直分量的長度小於 0.3。
- 和前一格相比，上方向多轉了超過 0.35 弧度。

不可靠的區段不使用內插值。程式從前一個可靠的位置開始，用最小旋轉把上方向沿曲線傳遞（parallel transport）。到達下一個可靠的位置時，兩者會有一個夾角，程式再用 smoothstep 把這個夾角平滑地分配到整個區段。如果區段太短，每單位長度的扭轉超過 0.2 弧度，程式會把區段加長。

## 6. 火車、轉向架和乘客

程式位置：`src/world/Train.cpp`、`src/world/TrainParts.cpp`、`src/core/ModelsTrain.cpp`。

火車的位置用火車頭前轉向架的弧長記錄。每節車廂長 10，車廂之間相隔 1.5，前後轉向架相距 6。

車廂是剛體，所以兩個轉向架之間的**直線距離**必須固定。在彎道上，直線距離比弧長短。程式從前轉向架往後搜尋，再用二分法找到直線距離剛好等於 6 的位置。下一節車廂的前轉向架也用同樣的方法決定，直線距離是 5.5。因此車廂在急彎中仍然保持相連，車輪也都落在軌道上。

- 每個轉向架使用自己位置上的軌道框架，所以會獨立轉向。
- 車身的前方是後轉向架指向前轉向架的方向，車身的上方是兩個轉向架上方向的和。

車上視角的視線從後轉向架指向前方 10 單位的軌道，並使用車身的上方向，所以畫面穩定，在迴圈中也不會翻轉。

火車下坡時，乘客會舉起雙手。切線的 $y$ 分量小於 $-0.25$ 時開始舉手，大於 $-0.1$ 時才放下，避免在小起伏中反覆切換。乘客由身體、上臂和前臂組成，手臂的角度連續內插。每一排依序延後開始，所以動作會從前排往後排傳過去。

### 車輪

車輪滾動時不打滑，所以轉角等於行駛距離除以半徑：$\theta=d/r$。一般車輪的半徑是 0.92，動輪的半徑是 1.25。

每個轉向架各自計算行駛距離。火車的位置 $s$ 每跑完一圈就會歸零，所以程式另外記錄一個不歸零的里程 $m$。第 $k$ 個轉向架的行駛距離是 $d_k=m+(s_k-s)$，其中 $s_k$ 是它的弧長。轉角直接由位置算出，所以前進、倒車和跨過起點時都不會累積誤差。

### 火車頭的連桿

程式位置：`solveSliderCrank`、`runningGear`。

動輪、主連桿和活塞組成曲柄滑塊機構。以主動輪的軸心為原點，$x$ 朝前，$y$ 朝上。曲柄長 $r=0.55$，主連桿長 $l=1.9$，汽缸比軸心高 $e=0.35$。曲柄轉角為 $a$ 時，曲柄銷的位置是 $p=(r\sin a,\;r\cos a)$。十字頭只能沿著 $y=e$ 滑動，而且和曲柄銷的距離是 $l$，所以：

$$
x_c=p_x+\sqrt{l^2-(e-p_y)^2}
$$

連接兩個動輪的側連桿永遠保持水平，跟著曲柄銷平移。左右兩側的曲柄相差 90 度，和真正的蒸汽火車一樣。

![火車頭的動輪、連桿和活塞](images/locomotive.jpg)

## 7. 重力模式

程式位置：`Train::advanceByPhysics`。

重力模式使用能量守恆，加上滾動摩擦和空氣阻力。火車移動 $\Delta s$、平均高度改變 $\Delta h$ 時：

$$
v'^2=v^2-2\left(g\,\Delta h+(\mu g+k v^2)\,\Delta s\right)
$$

其中 $g=15$、$\mu=0.012$、$k=0.0015$。高度使用所有車廂的平均值，因此長火車越過山頂時，速度變化比較平緩。

上坡時，如果速度低於鏈條的速度，鏈條會用加速度 20 把火車拉到鏈條速度，也就是面板上的 `Speed`，但至少是 4。平地和下坡時，驅動輪只維持鏈條速度的一半。因此火車不會停在半路，而第一個大下坡仍然明顯加速。在 `big_drop.txt` 上，`Speed` 為 25 時，速度大約在 24 到 42 之間變化。

模擬步長不超過 1/120 秒。

火車的測試在 `tests/test_train.cpp`。導覽的 WHEELS AND GRAVITY 會顯示下坡時的速度。

## 8. 軌道網格、支架和自適應取樣

程式位置：`src/world/TrackMesh.cpp`、`src/core/Sweep.cpp`。

### 掃掠

`sweep()` 把 2D 截面沿著一串框架移動。截面上的點 $(x,y)$ 在框架 $i$ 的位置是 $C_i+xR_i+yU_i$。截面的尖角會保留硬邊，圓滑的角會平均法線。開放的路徑兩端用 ear clipping 三角化封口，因此凹多邊形也可以使用。

掃掠用於鐵軌、枕木、支架的橫梁、隧道的內壁和地板。鯨魚的肋骨和海龍的觸手也沿曲線掃掠，但是半徑會變化。

### 鐵軌和枕木

- 鐵軌的截面是工字形。兩條鐵軌由中心線沿側向 $R$ 偏移，而不是在世界座標平移控制點，所以間距固定。
- `Linear` 軌道的轉角使用斜接（mitre joint），避免轉角處的軌距變窄。
- 枕木依弧長等距排列，間距約 3 單位，並用 instancing 繪製。

### 支架

程式位置：`src/world/TrackSupports.cpp`。測試：`tests/test_supports.cpp`。

支架約每隔 18 單位一座，由兩支斜柱、橫梁和交叉斜撐組成，一直延伸到地面或海底。難處在於軌道會交叉：支架不能擋住下層軌道的火車。

1. 先算出每一段軌道的「行車空間」：高度 9.6 以下，兩側各 4.15；再往上收窄，在高度 13.35 時是 2.7。
2. 由上往下規劃每一支柱腳。柱腳從離中心線 2.5 單位的地方開始，每下降 1 單位就往外斜 0.09 單位。
3. 把下方所有行車空間投影到柱腳的路徑上，得到不能使用的範圍，再選擇離原位最近的空位。柱腳最多可以往外移到 16 單位。
4. 找不到空位時，沿著軌道前後移動 6 單位以內再試一次。
5. 最後檢查相鄰支架的距離。距離超過 27 單位的地方，再找一次可以放的位置。

柱腳跨到下層軌道兩側的寬支架，也會順便支撐下層軌道。軌道太陡、上下顛倒或貼近地面的地方不放支架。

`spiral.txt` 繞了很多圈，是最難的例子：全長 1,291 單位，有 74 座支架，最長的無支架區段是 23.9 單位。

![spiral.txt 的軌道有好幾層，支架站在下層軌道的兩側](images/supports.jpg)

### 自適應取樣

程式位置：`Track::sampleAdaptive`、`Track::deviation`、`src/render/SampleMarks.cpp`。

鐵軌是由直線段組成的。取樣的目標是讓每一段直線和真正的曲線差得一樣遠，這樣用最少的點就能得到同樣的準確度。

長度 $h$ 的直線段，離半徑 $r$ 的圓弧最遠是 $h^2/8r$，也就是 $h\cdot\Delta\theta/8$，其中 $\Delta\theta$ 是切線的轉角。鐵軌在中心線旁邊 $w=2.5$ 單位，所以還要考慮外側的弧長和軌道的扭轉 $\Delta\varphi$。每一小格的誤差是：

$$
e=\frac{(h+w\,\Delta\theta)\,\Delta\theta+w\,\Delta\varphi^2}{8}
$$

直線段的誤差和長度的平方成正比，所以每一小格的「成本」取平方根，再加上最長 12 單位的限制：

$$
c=\max\left(\sqrt{\frac{e}{0.015}},\;\frac{h}{12}\right)
$$

把總成本等分，每一個取樣間隔的誤差就大約都是 0.015 單位。因此急彎處較密，平直處較疏。關閉 `Adaptive rails` 時，每隔 1 單位取一個樣本。

`Track::deviation` 會量出實際的最大誤差：在每一段的 15 個位置，比較直線段和左右兩條鐵軌的真正位置。下表用同樣的點數比較兩種取樣：

| 軌道 | 長度 | 每 1 單位一點 | 自適應 | 鐵軌三角形 | 自適應的最大誤差 | 同樣點數、等距的最大誤差 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `archipelago.txt` | 708 | 708 | 225 | 33,984 → 10,800 | 0.016 | 0.036 |
| `sea_loop.txt` | 640 | 641 | 261 | 30,768 → 12,528 | 0.020 | 0.056 |
| `corkscrew.txt` | 618 | 618 | 277 | 29,664 → 13,296 | 0.020 | 0.054 |
| `big_drop.txt` | 578 | 578 | 224 | 27,744 → 10,752 | 0.016 | 0.046 |
| `uneven_flat.txt` | 380 | 380 | 141 | 18,240 → 6,768 | 0.023 | 0.097 |
| `figure8.txt` | 509 | 510 | 198 | 24,480 → 9,504 | 0.015 | 0.066 |
| `sqiggle.txt` | 505 | 506 | 206 | 24,288 → 9,888 | 0.016 | 0.118 |

在編輯模式可以直接看到差別。`Show rail samples` 用黃點標出取樣位置，`Compare with even spacing` 用青色畫出同樣點數的等距取樣。這時兩者都只使用一部分的點（預設是六分之一），差別才看得見。

![sqiggle.txt，兩者都是 35 個點：青色的等距取樣偏離 2.88 單位，黃點的自適應取樣是 0.58 單位](images/compare.jpg)

### 隧道和地形

程式位置：`src/world/Earthworks.cpp`、`src/core/ModelsTunnel.cpp`、`src/core/ModelsIsland.cpp` 的 `reshapeIsland`。

軌道改變時，程式先算出新的地面高度，再重建受影響的三角形。

**哪裡是隧道。** 軌道每隔大約 1.5 單位取樣一次。軌道上方的天然岩層超過 4.5 單位，而且最厚的地方至少有 6 單位時，這一段會成為隧道。隧道至少長 15 單位。軌道太陡、太傾斜或急轉彎的地方不建造隧道。

**新的地面高度**是下面兩個高度中較低的一個：

- 加高後的山。隧道上方的岩層太薄時，山會自動加高，蓋住隧道。遠離洞口的地方會加上雜訊和階梯，看起來像島上原本的岩壁。
- 路塹。離路基邊緣 $x$ 單位的地方，高度是 $h_{bed}+2.2x+0.35x^2$，所以越往外越陡。

**洞口。** 洞口的地面有高低差：前面是路基，後面是山。`reshapeIsland` 沿著洞口的平面切開三角形，讓高低差剛好落在岩壁的位置。岩壁是圍繞洞口的一圈一圈頂點，用雜訊推出凹凸。它的寬度由前方的地面決定，左右兩邊分開計算。

**鯨骨拱門。** `whaleBones()` 沿著軌道的座標框架放置肋骨。每根肋骨是半徑漸變的管子：從脊椎往下繞過半圓，再直直插進地面，底部稍微內收並往後傾。洞口外最多有 4 對，越往外越大。`Earthworks::ribs()` 會檢查兩隻腳下方的地面高度，如果地面太低、在海面下，或太靠近另一段軌道，就不放置那一對。隧道裡的肋骨貼著岩壁，每隔約 7 單位一對。脊椎骨沿著頂端排列，把所有的肋骨連在一起。

![鯨骨拱門和岩壁](images/tunnel.jpg)

**內壁。** `tunnelLining` 把「直牆加半圓拱」的截面沿著軌道掃過。截面保持直立。軌道有坡度時，截面的高度乘上 $1/\cos\theta$，所以垂直於軌道的空間不會變小。

遊戲也使用同一份地形，所以子彈和追蹤鏡頭會配合新的山。擋住火車的樹、岩石和燈塔會自動移除。`tests/test_tunnel.cpp` 檢查岩層的厚度、洞口沒有縫隙，以及沒有任何東西伸進火車的空間。

## 9. 用滑鼠畫軌道

程式位置：`src/ui/SketchTool.cpp`（輸入和動畫）、`src/world/SketchLoop.cpp`（把線變成可以行駛的圈）、`src/world/CurveFit.cpp`（曲線擬合）、`src/world/SketchTrack.cpp`（高度和傾斜）。測試：`tests/test_sketch.cpp`、`tests/test_curve_fit.cpp`。

使用者按 K，在俯視圖上畫一條線。程式把這條線變成 6 到 40 個 B-spline 控制點，得到火車真的能行駛的軌道。

**1. 平滑。** 滑鼠的取樣間距不固定，所以先沿著線每隔 4 單位重新取點，再用權重 $\tfrac14,\tfrac12,\tfrac14$ 平均 4 次，去掉手的抖動。

**2. 接成一圈。** 首尾的距離在 20 單位以內時直接相連。否則用 Dubins 路徑回到起點，也就是「轉彎、直線、轉彎」的組合，選擇代價最低的一條。

**3. 放寬急彎。** 火車需要的最小半徑是 $R=22$。如果兩點之間沿著線的距離是 $a$，在半徑 $R$ 的圓上，兩點的直線距離至少是

$$
\lVert p_i-p_j\rVert\ge2R\sin\frac{a}{2R}
$$

太近的點就把兩點一起推開，重複 90 次。同一個步驟也讓並排的兩段軌道至少相距 13 單位。

**4. 擬合曲線。** 找出控制點 $P_j$，讓封閉的 cubic B-spline 最接近這些點：

$$
\min_{P}\;\sum_i\Bigl\lVert\sum_j B_j(u_i)\,P_j-q_i\Bigr\rVert^2
$$

這是線性最小平方問題，用 Cholesky 分解解正規方程式。參數 $u_i$ 一開始依弦長分配。解完之後，每個點用 Newton 法重新投影到曲線上最近的位置，再解一次，最多 12 次。沿著曲線方向的距離只占 0.001 的權重，因為點在曲線上前後滑動並不影響形狀。

程式從 6 個控制點開始增加，直到最大誤差不超過 1.6 單位，所以控制點的數量是最少的，之後也容易編輯。

**5. 高度。** 鐵軌最低是 12 單位，高於所有的海浪。沿路加上餘弦形狀的小山，每座長約 190 單位，最高 26 單位，坡度不超過 0.30。線交叉時，其中一段升高到另一段上方 17.5 單位，坡度不超過 0.40。遇到低的島時，軌道從地面上方 6 單位通過；遇到高的島時，軌道從較低的高度穿過，[第 8 節](#8-軌道網格支架和自適應取樣)的地形程式會自動建造隧道。

**6. 傾斜。** 彎道往內側傾斜 $\min(9/r,\;0.28)$ 弧度，$r$ 是彎道的半徑。

放開滑鼠之後，墨水線在 0.55 秒內流動到擬合的曲線上，控制點再依序彈出。整個過程只算一個復原步驟。測試使用心形、8 字形、星形、很短的線和亂畫的線，另外加上亂數產生的線。能夠辨認的線都會得到軌道，而且每條軌道的彎道半徑、坡度和淨空都符合限制。無法辨認時，程式顯示原因，並保留原來的軌道。

![左邊是手繪的線，右邊是程式產生的軌道](images/sketch.jpg)

## 10. 水面的波浪

程式位置：`src/render/Water.cpp`、`WaterSim.cpp`、`HeightMapSequence.cpp` 和 `assets/shaders/water_surface.glsl`。

基本的水面由三種波組成。每一種波各自提供高度和斜率 $(h,\partial h/\partial x,\partial h/\partial z)$，水面是三者的和：

$$
h=h_{sine}+h_{map}+h_{wave},\qquad N=\frac{(-\partial h/\partial x,\;1,\;-\partial h/\partial z)}{\lVert\cdot\rVert}
$$

Vertex shader 用高度移動網格頂點，fragment shader 用斜率計算每個像素的法線。

### 正弦波

$$
h_{sine}=\sum_{i=1}^{6}A_i\sin(\mathbf{k}_i\cdot\mathbf{x}-\omega_i t),\qquad \lVert\mathbf{k}_i\rVert=\frac{2\pi}{\lambda_i},\quad \omega_i=\sqrt{9.81\,\lVert\mathbf{k}_i\rVert}
$$

波長從 8.5 到 46，方向各不相同，主要的波向是 15 度和 −20 度。$\omega$ 使用深水波的色散關係，所以長波跑得比較快。斜率由解析微分得到。網格太粗，無法表現某個波長時，該波的振幅會淡出，避免鋸齒。

浪峰的泡沫由「到浪峰的距離」決定。設 $u$ 是沿著主要波向的水平距離。浪峰的斜率是零，所以離浪峰的距離大約是：

$$
\delta\approx\left|\frac{\partial h/\partial u}{\partial^2h/\partial u^2}\right|
$$

$\delta$ 小於線寬，而且二次導數是負值時，就畫泡沫，再用雜訊撕成一段一段。坡面另外分成面向太陽、背向太陽和浪峰三種色調。

同一組公式也有 CPU 版本 `sineWaveHeight()`，讓船、浮標、寶箱和道具跟著海浪起伏，不需要從 GPU 讀回資料。

### 高度圖

200 張圖以每秒 30 張的速度循環播放。程式把圖片縮小成 256×256，存進 texture array。每個 frame 內插相鄰的兩張，再用 3×3 Sobel 計算斜率，並產生 mipmap。Sobel 也能平滑 8-bit 圖片的階梯。水面用兩種大小和方向疊加同一張結果，隱藏重複的圖樣。讀取時使用比正常粗 1.2 級的 mipmap，所以遠處的小浪不會變成雜點。

### 波動方程式

$$
\frac{\partial^2h}{\partial t^2}=c^2\left(\frac{\partial^2h}{\partial x^2}+\frac{\partial^2h}{\partial z^2}\right)
$$

模擬範圍是原點周圍 ±200 單位，解析度為 512×512，波速 $c=14$。兩張 RG32F 貼圖輪流當來源和目標，分別儲存目前和上一步的高度。更新公式是：

$$
h^{n+1}=h^n+d\,(h^n-h^{n-1})+C^2\,\nabla^2h^n,\qquad C=\frac{c\,\Delta t}{\Delta x}
$$

$d$ 是面板上的 `Persistence`。Laplacian 使用九點公式，讓漣漪保持圓形：

$$
\nabla^2h\approx\frac{4\sum h_{edge}+\sum h_{corner}-20\,h_{center}}{6}
$$

**穩定條件。** 沒有阻尼時，顯式積分要求 $C^2\,\lambda_{max}\le4$。九點公式的最大特徵值是 $\lambda_{max}=16/3$，發生在兩個方向都逐格交替的波形。因此條件是：

$$
C^2\le\frac34
$$

$\Delta t=1/60$ 秒、$\Delta x=400/512=0.78125$ 時，$C\approx0.30$、$C^2\approx0.09$，遠低於上限。程式另外把 $C^2$ 限制在 0.5 以內。

**邊界。** 最外圈的格子使用單向波方程式讓波離開，外側 12% 的範圍再逐漸衰減，所以漣漪不會從邊界反彈。

**激起水波。** 水滴的形狀是 $(1-r^2)e^{-r^2}$，總水量為零。長條的浪會同時寫入目前和上一步的高度，兩者相差一步的距離，所以浪只往一個方向前進。

![由左到右：只有正弦波、加上高度圖、再加上波動方程式的漣漪](images/waves.jpg)

### 海龍的大浪

程式位置：`assets/shaders/water_wall.glsl`、`Water::Impl::setWall`、`WaterSim`。

波動方程式只能表現小的起伏。高度圖的每個位置只有一個高度，所以浪也不會前傾。大浪因此分成兩部分：模擬裡有一道真正的水波，負責漣漪；畫面上再把它畫成一面浪牆。

設 $a$ 是到浪峰的距離除以浪的寬度，$s$ 是沿著浪峰的距離。浪的形狀是：

$$
\ell=e^{-a^2}\,e^{-(s/70)^4}
$$

設 $H$ 是模擬裡水波的高度。畫出來的浪牆是它的兩倍高，浪頂再加上三組會移動的尖峰，$c_i=0.08,\,0.07,\,0.05$：

$$
h=2H\,\ell\left(1+\sum_{i=1}^{3}c_i\,\bigl(1-2\lvert\sin\phi_i\rvert\bigr)\right)
$$

頂點另外沿著行進方向移動 $1.1\cdot w\cdot\ell^2$，$w$ 是浪的寬度，所以越高的地方越往前傾。

浪牆在 0.6 秒內升起，以每秒 14 單位前進，和模擬的波速相同。碰到軌道之後，在 1.3 秒內倒下，泡沫在 3 秒內消失，只留下模擬的水波。關閉 `Wave equation` 時沒有大浪。

![大浪碰到軌道的瞬間：控制點發亮，等玩家拖回原位](images/broken-track.jpg)

### 漩渦

程式位置：`assets/shaders/whirlpool.glsl`、`whirlpool_color.glsl`、`src/game/Vortex.cpp`、`src/game/VortexView.cpp`。

漩渦的半徑 $R$ 最大是 17 單位。設 $t=(r/R)^2$，$r$ 是到中心的距離。海面的高度變化由三項組成：

$$
h=-11\,(1-t)^2\left(0.45+\frac{0.55}{1+t/0.09}\right)+5.06\;t\,(1-t)^2\sin\varphi+0.9\,e^{-\left(\frac{r/R-1}{0.17}\right)^2}
$$

- 第一項是漏斗，中心深 11 單位，越靠近中間越陡。
- 第二項是三條旋轉的螺旋浪，$\varphi=3\,(\theta+\omega t')+7.5\ln(r/R)$。對數螺旋在每個半徑的傾斜角度都相同。
- 第三項是外圍隆起的一圈水。

法線使用解析微分。水面網格在漏斗附近往中心集中，密度最多是原來的兩倍，所以陡坡仍然平滑。泡沫的花紋跟著水旋轉；程式讓兩份花紋輪流淡入和淡出，避免花紋越捲越細。

按 `Showcase` 的 `Open a whirlpool` 就能單獨觀察。

![漩渦：漏斗、螺旋的泡沫，以及水柱上的心臟](images/funnel.jpg)

## 11. 水面的反射、折射和焦散

程式位置：`src/render/Water.cpp`、`assets/shaders/water.frag`、`caustics.vert`。

### 天空的反射和折射

程式把天空畫進 cubemap（每面 512×512，Low 畫質是 256×256）。雲會移動，所以每個 frame 重畫其中一面，六個 frame 完成後再換上新的 cubemap。`Scene reflection` 或 `Scene refraction` 關閉時，水面直接用反射或折射向量查詢 cubemap。

### 場景的反射和折射

1. **反射 pass。** 鏡頭對水面鏡射，解析度是視窗的一半，並用 clip plane 移除水面以下的物件。單純鏡射會讓三角形的正反面顛倒，所以影像同時上下翻轉，取樣時再翻回來。
2. **折射 pass。** 使用原本的鏡頭，移除水面以上的物件，同時保留深度。
3. **合成。** 水面 shader 沿著反射向量走一段固定距離，投影回畫面後讀取反射影像。折射方向由 Snell 定律求得；shader 使用折射深度，反覆 2 次找出光線碰到水底的位置，再讀取折射影像。計算倒影時，最細的小浪只使用 40 % 的斜率，倒影才不會碎成細條。

兩個 pass 的 clip plane 都多保留一小段，避免波谷露出空隙。水越深，折射的顏色越接近深紫色。

反射率 $F$ 使用非偏振光的精確 Fresnel 公式。設 $c=\cos\theta_i$、$g=\sqrt{\eta^{-2}-1+c^2}$，其中 $\eta$ 是視線這一側和另一側的折射率比：

$$
F=\frac12\left(\frac{g-c}{g+c}\right)^2\left(1+\left(\frac{c(g+c)-1}{c(g-c)+1}\right)^2\right)
$$

$g^2\le0$ 時為全反射。從水上看時，反射的比例是 $0.12+0.75F$，這是配合畫風的調整。

水面還加上岸邊的泡沫、浪頭的泡沫、漣漪的亮線、波谷的網點、太陽的反光，以及燈塔的光帶。鏡頭低於水面時，會改用水下的計算方式。

### 焦散

程式位置：`caustics.vert`、`caustics.frag`、`scene.frag` 的 `applyCaustics`、`src/render/FocusArea.cpp`。

淺水底的亮線網紋由折射後的光線計算，沒有使用預先畫好的圖案。

**範圍。** 貼圖無法用足夠的解析度涵蓋整片海，所以只畫鏡頭正在看的正方形範圍。中心是視線和海面的交點，半邊長是 $32\cdot2^{k/2}$（$k=0,\dots,4$）。中心會對齊格點，所以鏡頭小幅移動時不需要重畫。近處的陰影貼圖也使用同一個範圍。

1. 把 288×288 格的網格放在範圍內的海面上（Low 畫質是 144×144）。
2. 每個頂點依水面法線折射陽光，得到方向 $r$。平靜水面的折射方向是 $r_0$。光線在深度 $D=7$ 的平面上，被波浪推開的距離是

$$
s=\frac{r_{xz}}{-r_y}(D+h)-\frac{r_{0,xz}}{-r_{0,y}}D
$$

3. 頂點移動 $s$ 之後畫進 1024×1024 的貼圖（Low 畫質是 512×512）。每個像素的亮度是「原本的面積 ÷ 移動後的面積」。重疊的光使用加法混合，再做一次小範圍的模糊。

貼圖記錄的是光線**進入水面的位置**。場景 shader 從水下的點 $P$ 沿著 $r_0$ 往回走，找到入水的位置再查詢貼圖：

$$
q=P_{xz}-r_{0,xz}\frac{P_y}{r_{0,y}}
$$

因此斜坡、岩石側面和支架上的亮紋也落在合理的位置。

上色分成兩階。亮度超過 1.15 時，加上淡淡的光暈。亮度超過 $\max(1.45,\;1.35\,\bar E)$ 時，畫成亮線，其中 $\bar E$ 是附近約 2 單位的平均亮度，由 mipmap 取得。這個條件會排除大浪造成的大片亮區，只留下光線真正交會的地方。亮紋隨深度變淡，陰影中只保留 12%。

![由左到右：關閉折射、開啟折射、再開啟焦散](images/caustics.jpg)

## 12. 漫畫風格和其他畫風

![左上：關閉所有效果。右上：加上色階。左下：再加上網點。右下：再加上描邊](images/comic.jpg)

### 分階上色和網點

程式位置：`assets/shaders/style.glsl`。

光照強度是 half-Lambert：$l=0.5\,(N\cdot L)+0.5$。陰影中的 $l$ 最多是 0.42。

1. $l$ 在 0.55 到 0.57 之間切換，形成兩個色塊。亮面偏暖色，暗面偏紫色。
2. 網點排列在旋轉 45 度的方格上。視窗高度是 720 時，格寬是 6 像素，其他高度會等比例縮放。網點的半徑隨著變暗而增加，並稍微延伸到亮面。
3. 面向太陽的輪廓加上一圈橘色的邊光。
4. 背對太陽的暗面再加一階較亮的紫色補光，所以暗處的形狀仍然容易辨認。平坦地面上的陰影不受影響。
5. 海怪、飛魚和海龍在黃昏和暴風雨時，輪廓多一條細亮線，和紫色的海分開。線的寬度用 `fwidth` 換算成像素，最寬只有幾個像素，所以朝向鏡頭的觸手不會整片變亮。

色塊和網點可以用面板的 `Flat bands` 和 `Halftone dots` 分別關閉。關閉後改用連續的光影，可以比較兩種畫法。

金屬、岩石和地形使用同一組函式，再加上各自的細節。粒子也使用這組函式，所以煙團和場景的風格一致。

### 天空

程式位置：`sky.glsl`、`skybox.frag`。

天空是幾層波浪狀的色帶，加上扁平的雲和太陽。雲由四層雜訊相加，慢慢往下風處移動。每一個色階都用 `fwidth` 求出一個像素的寬度，只在這個寬度內漸變，所以邊緣平滑，而且清晰度和視窗相同。背景逐像素計算；cubemap 只用在水面的反射和折射。三種天氣的顏色在[第 14 節](#14-天氣燈塔和船)說明。

### 陰影

太陽有兩張 2048×2048 的陰影貼圖（Low 畫質是 1024×1024）。遠處的一張涵蓋全部五座島，一個 texel 是 0.29 單位。近處的一張涵蓋鏡頭正在看的範圍，一個 texel 是 0.06 到 0.17 單位。Shader 優先使用近處的貼圖，在它的邊緣逐漸換成遠處的貼圖。貼圖的位置會對齊 texel。取樣時沿法線偏移，再做 PCF（High 畫質 3×3，其他 2×2）。

車頭燈使用一張 512×512 的透視陰影貼圖，每 3 個 frame 更新一次。貼圖和畫它的矩陣一起保存，所以沒有更新的 frame 也會查到正確的位置。

### 描邊

程式位置：`assets/shaders/post_outline.frag`。

描邊有兩個來源：

- **深度。** 透視投影時，平面上的 $1/z$ 在畫面上是線性的。因此 $1/z$ 的二次差分在平面上等於零，和平面的角度無關，只有真正的深度落差才會產生線條。正投影時改用 $z$。
- **法線。** 線寬兩側的法線夾角夠大時，畫出摺痕。

程式在四個方向檢查，並只把深度線畫在較近的物件上。線條隨距離淡出，寬度跟著視窗高度縮放。遠處鐵軌兩側的線幾乎碰在一起，中間剩下的亮點會閃爍，所以距離 90 到 180 單位時，鐵軌本身也逐漸換成墨線的顏色。

### FXAA

FXAA 處理完成後的畫面。Shader 比較中心和四個角落的亮度，找出邊緣的方向，再沿著邊緣取樣和混合。如果較長的模糊超出原本的亮度範圍，就改用較短的模糊。

### 衝刺效果

程式位置：`assets/shaders/post_final.frag`。

- **速度線（預設）。** 依極座標把畫面切成許多扇形，用亂數決定哪些扇形出現，每秒重畫 12 次。
- **放射模糊。** 往畫面中心取樣 14 次。
- **色散扭曲。** 畫面向內彎曲，紅、綠、藍使用不同的彎曲量。

![衝刺時的速度線](images/speed-lines.jpg)

### 四種畫風

程式位置：`src/render/ArtStyle.h`、`assets/shaders/realistic.glsl`、`assets/shaders/drawn.glsl`。

![左上：漫畫。右上：寫實。左下：色鉛筆。右下：浮世繪](images/styles.jpg)

面板的 `Style` 和設定頁的 `STYLE` 可以隨時切換。所有 shader 共用 `uStyle`，所以場景、海面、天空、粒子和光束會一起改變。導覽固定使用漫畫風。

**寫實。** 表面使用 Cook-Torrance 模型：

$$
f_r=\frac{D(h)\,F(v,h)\,G(l,v)}{4\,(n\cdot l)(n\cdot v)}
$$

$D$ 是 GGX 分布，$G$ 是 Smith-Schlick 遮蔽項，$F$ 是 Schlick 近似。每種材質有自己的粗糙度，火車和鐵軌的金屬部分反射自己的顏色。環境光取自同一個天空函式。

海水先依照 Beer-Lambert 定律吸收光線：穿過 $s$ 單位的水之後，紅、綠、藍剩下 $e^{-0.34s}$、$e^{-0.11s}$、$e^{-0.085s}$，所以深的地方偏藍綠色。水面再用菲涅耳項混合天空和場景的倒影，用 GGX 計算太陽的反光。小到看不見的波浪改用較大的粗糙度代替。面向太陽的浪峰會透光。

天空是三段漸層，加上 Henyey-Greenstein 函式算出的太陽光暈，以及兩層 fbm 雜訊的雲。最後用 ACES 曲線的近似式壓縮亮度。

**色鉛筆。** 場景先用連續的光影畫出來，最後一個 pass 再換成筆觸。越暗的地方疊越多層平行線，最多三層，每層的方向不同，第一層的方向隨表面的法線改變。線的寬度由雜訊控制，像是不平均的下筆力道。輪廓用和描邊相同的深度、法線判斷，但查詢的位置用雜訊偏移，而且畫兩次，所以像手繪線。

**浮世繪。** 海、天空和光線都換成另一組顏色，海是普魯士藍。最後一個 pass 把亮度分成 7 階，像是只有幾塊色版；再加上扭曲的正弦波形成的木紋，以及紙張的纖維。輪廓沿用描邊，顏色改成深藍。

紙紋和筆觸固定在螢幕上，鏡頭移動時不會在物件表面爬動。

### 準星周圍的網點開口

程式位置：`style.glsl` 的 `aimOpening`。

自己的火車和煙擋住準星時，會變成網點，露出後面的目標。設 $\mathbf a$ 是準星的方向，$\mathbf e$ 是從鏡頭到片段的單位向量，開口的程度是 $\operatorname{smoothstep}(0.982,\,0.997,\,\mathbf a\cdot\mathbf e)$。Shader 把它當成網點的面積，網點蓋住的像素直接 `discard`。因為沒有使用半透明，所以不需要排序，深度和描邊也維持正確。

### Dithering

程式位置：`assets/shaders/dither.glsl`。

螢幕的每個顏色只有 256 階，所以大片漸層的天空會出現一條一條的色帶。程式在最後一個 pass 加上不到一階的亂數：

$$
c'=c+(h_1+h_2-1)\cdot\min\left(c,\;1-c,\;\tfrac1{255}\right)
$$

$h_1$ 和 $h_2$ 是由像素位置得到的兩個亂數，相加後是三角形分布。相鄰的像素隨機落在上一階或下一階，平均起來就是正確的顏色。最後一項讓純黑和純白不受影響。面板的 `Dithering` 可以開關。

## 13. 貼圖技術

程式位置：`src/render/SceneRenderer.cpp`、`assets/shaders/scene.frag`。

- **岩石 normal map。** 程式產生一張 256×256 的 normal map。高度由 Voronoi 切面和三層雜訊組成，再用差分算出法線。模型沒有合適的 UV，所以使用 triplanar mapping：從三個軸向取樣，依法線的四次方加權混合。這個 normal map 用於岩石和隧道口的岩壁，可以用 `Rock normal map` 開關。
- **地形材質。** Shader 用 triplanar 雜訊混合草地斑塊、沙紋、岩層和水邊的潮濕帶，並依坡度和高度切換。
- **投影式車頭燈。** 車頭燈是一個投影貼圖聚光燈。Shader 把世界座標乘上燈的 view-projection 矩陣，再讀取 512×512 的光斑貼圖。貼圖裡是火車頭的剪影和放射光線。亮度依距離和表面角度衰減，並用自己的陰影貼圖判斷是否被擋住。
- **貼圖動畫位移。** 高度圖和波動方程式的結果在 vertex shader 中讀取，直接移動水面的頂點。

### 隧道岩壁的視差遮蔽貼圖

程式位置：`scene.frag` 的 `caveRelief` 和 `reliefLight`、`SceneRenderer.cpp` 的 `makeCaveTexture`。

岩壁的幾何只有平滑的拱形，石塊的凹凸來自一張程式產生的 512×512 貼圖。貼圖用 Voronoi 切出不規則的石塊，每一塊有自己的高度和傾斜。RGB 存放法線，A 存放高度。最高的石塊和裂縫底部相差 0.75 單位。

1. 用切線、副切線和法線把視線轉換到牆面的座標。
2. 從牆面往裡面一步一步前進，直到視線低於高度貼圖。High 畫質的步數是 10 到 44，視線越斜、距離越近，步數越多。距離遠或畫質較低時，步數會減少。
3. 把最後一步再對分四次，然後做線性內插，得到交點，再用交點的座標讀取顏色和法線。對分讓石塊的邊緣保持平滑，不會露出每一步的階梯。
4. 從交點分別朝太陽和車頭燈再走 14 步（High 畫質）。被其他石塊擋住的地方就是陰影。

高度貼圖的 mipmap 層級由位移前的座標計算。位移後的座標在石塊邊緣不連續，如果直接用它的微分，每塊石頭的邊緣都會出現雜點。視差在距離 45 到 80 單位之間逐漸消失，遠處只剩下法線貼圖。

![由左到右：平面的牆、加上法線貼圖、再加上視差](images/parallax.jpg)

### 火車上的貼紙

程式位置：`src/world/Stickers.cpp`、`src/core/StickerArt.cpp`、`src/render/StickerBook.cpp`、`src/ui/StickerTool.cpp`。

一張貼紙有車廂、中心點、法線、上方向和邊長。這些數值都使用車廂自己的座標，所以貼紙會跟著火車移動。

1. **找位置。** 滑鼠的射線和車身的三角形求交（Möller-Trumbore）。程式在交點周圍再射出 8 條射線，把法線平均，所以貼紙不會因為窗框或飾條而突然傾斜。
2. **裁切。** 貼紙沿著法線投影，範圍是一個方盒。程式取出方盒裡的車身三角形，用方盒的六個平面裁切，留下來的多邊形就是貼紙的網格。因此貼紙會沿著鍋爐彎曲，也會貼在窗框上。和投影方向幾乎平行的面會略過，不然圖片會被拉成長條。
3. **貼圖座標。** 頂點在方盒裡的位置就是貼圖座標，公式在下面。
4. **繪製。** 貼紙和車身的表面重疊，所以用 polygon offset 往鏡頭移近一點。後貼的移近得比較多，會蓋住先貼的。Alpha 小於 0.5 的像素直接丟棄，其餘的像素和車身使用同一套上色，所以貼紙也有網點和陰影。

$$
u = \frac{(p - c)\cdot r}{s} + \frac12, \qquad v = \frac{(p - c)\cdot t}{s} + \frac12
$$

$p$ 是頂點，$c$ 是貼紙的中心點，$r$ 和 $t$ 是貼紙的右方向和上方向，$s$ 是邊長。

拖曳時，只有正在移動的那一張需要重新裁切。

內建的 8 張貼紙沒有圖檔。程式用有號距離函數（signed distance function）組合圖形，畫成 256×256 的貼圖，最外面是一圈白邊。使用者的圖片會縮小到邊長最多 1024，並在外圍加上透明的邊，避免邊緣的顏色被拉長。

![貼紙沿著鍋爐彎曲，也蓋過車身的飾條](images/stickers.jpg)

## 14. 天氣、燈塔和船

### 三種天氣

程式位置：`src/world/Weather.cpp`、`assets/shaders/style.glsl` 的 `byMood`。

天氣有傍晚、黃昏和暴風雨。程式只保存兩個數字：黃昏的程度和暴風雨的程度，都在 0 到 1 之間。切換天氣時，它們在 5 秒內慢慢改變。每一種顏色都有三個版本，shader 用 `byMood(sunset, dusk, storm)` 混合，所以天空、水面、陰影和邊光會一起改變。暴風雨時，正弦波的高度乘上 1.3。

遊戲的第一幕使用傍晚，第二幕使用黃昏，第三幕使用暴風雨。

![左邊是黃昏和燈塔的光束，右邊是暴風雨和閃電](images/weather.jpg)

### 雨

程式位置：`src/render/Storm.cpp`、`rain.vert`、`storm_sea.glsl`。

畫面上有 700 條雨絲，全部用一次 instanced draw call 繪製。雨絲沒有儲存狀態，位置直接由時間算出。鏡頭周圍有一個 $70\times46\times70$ 的方盒，雨滴在裡面循環：

$$
p=p_{min}+\bigl((p_0+v\,t-p_{min})\bmod b\bigr),\qquad v=(12,\,-58,\,5)
$$

$p_0$ 是亂數決定的起點，$b$ 是方盒的大小。鏡頭移動時，雨滴在世界中的位置不變。

程式另外從正上方畫一張 512×512 的深度貼圖。雨滴比貼圖記錄的高度低，就表示上方有遮蔽，所以隧道裡和軌道下方沒有雨。海面上的水圈使用同一張貼圖，由 shader 直接計算：海面切成邊長 5 單位的方格，每一格依照亂數在不同的時間出現一圈水紋。

### 閃電

程式位置：`src/world/Weather.cpp`、`bolt.vert`。

暴風雨時，每隔 6 到 11 秒出現一次閃電。一次閃電有一個弱的和一個強的閃光，所以每秒最多閃兩次。閃光的時候，天空變成亮紫色，陸地和火車變成剪影，和漫畫的畫法相同。閃電的形狀由 59 個 instance 組成：13 段主幹、4 條各 4 段的分支、它們的外框，以及一片光暈。轉折的位置由亂數決定。

雷聲依照距離延後：距離除以每秒 200 單位。真正的聲音快得多，但是場景很小，放慢之後才聽得出先後。海龍預告攻擊時不會出現閃電，避免干擾玩家。對閃光敏感的人可以在設定頁關閉閃電。

### 燈塔的光束

程式位置：`src/render/LightBeam.cpp`、`beam.glsl`、`beam.vert`、`beam.frag`。

每座燈塔有兩道相反方向的光束，每秒轉 60 度。光束是長 150 單位的圓錐，距離燈 $s$ 單位時，半徑是 $1+0.105\,s$。圓錐只是用來決定要處理哪些像素。Fragment shader 對每一條視線算出和光束中心軸最接近的位置，再由這個最短距離和半徑的比例決定亮度，所以光束看起來是一團發光的空氣，而不是一個塑膠殼。亮度最後轉成網點。

光束也會照亮島嶼、火車和海面。海面上的反光不是單純的一條直線：波浪的坡度要剛好是 $d$，才能把燈光反射到眼睛。海面坡度的分布接近常態分布（Cox 和 Munk，1954），所以亮度的權重是 $e^{-30d^2}$。最後得到一條朝向鏡頭、向兩側碎開的光帶。

### 風

程式位置：`wind.glsl`。

風速隨時間和位置改變，由一張往下風處移動的雜訊決定，所以可以看到一陣一陣的風掃過樹林。棕櫚樹的彎曲量是：

$$
b=f\,\bigl(0.02+0.05\,g+0.018\sin(1.9t+\varphi)\bigr)+0.08\,q
$$

$f$ 是風力，$g$ 是陣風，$\varphi$ 是每棵樹不同的相位，$q$ 是風力超過 1 的部分，只有暴風雨時大於 0。葉子除了跟著樹幹移動，還會繞著樹冠轉動。模型的 UV 記錄每個頂點可以移動多少，所以同一種模型仍然只用一次 draw call。

### 船和浮標

程式位置：`src/world/Boats.cpp`、`wake.glsl`。

海上有 4 艘帆船和 8 個浮標。程式從中心往 180 個方向各找出一個安全的距離，要避開軌道、島嶼和淺灘，再做平滑，得到一條封閉的航線。船以每秒 5.5 單位前進，船帆依風向擺到左側或右側，船後方有 V 形的航跡。軌道改變時，航線會重新計算。

暴風雨時，船加速到每秒 12 單位，開到島的背風面停下來，並縮小船帆。`tests/test_boats.cpp` 在每一條軌道上模擬，確認船不會碰到軌道、島嶼或其他船。

## 15. 像素碎裂

程式位置：`assets/shaders/scene.glsl`、`ParticleSystem::shatter`。

被打倒的海怪會碎成方塊。模型空間切成邊長約 1.1 的立方體，每個立方體用雜訊得到一個消失的時刻：

$$
m=0.999\,\bigl(0.35\,\mathrm{patch}+0.65\,\mathrm{hash}\bigr)-a
$$

$a$ 從 0 增加到 1。$m<0$ 的立方體整塊消失，即將消失的立方體會發光。陰影 pass 使用相同的函式，所以影子也會同步碎裂。同時，粒子系統會放出方形碎片。

這個效果可以用 `Showcase` 的 `Dissolve` 滑桿慢慢觀察，或按 `Shatter` 播放一次。

![海怪碎成方塊，右邊是融合的墨汁](images/pixels.jpg)

## 16. 程式化建模

程式位置：`src/core`。

- **L-system 棕櫚樹。** 第一組規則 $T\to F{+}T$ 展開 7 次，長出樹幹。接著 $T$ 變成樹冠，每片葉子再由 $L\to S\,v\,L$ 展開 6 次。Turtle 解讀符號：`F` 是樹幹、`+` 是彎曲、`S` 是葉片、`v` 是下垂、`[` 和 `]` 儲存並恢復狀態。場景使用 8 種不同參數的樹。
- **Loop subdivision。** 海怪、海龍的頭骨和下巴由低面數的控制網格產生，可以細分 0 到 3 次。新的邊點是 $\tfrac38(a+b)+\tfrac18(c+d)$。舊頂點移到 $(1-n\beta)v+\beta\sum v_j$，其中 $\beta=\tfrac1n\left(\tfrac58-\left(\tfrac38+\tfrac14\cos\tfrac{2\pi}{n}\right)^2\right)$。邊界保持固定。顏色記錄在面的角落，所以不同顏色的分界線在細分後仍然清楚。
- **參數化模型。** 燈塔、棕櫚樹、岩石和島嶼都由一組參數產生。例如燈塔的參數是高度、半徑、條紋數和油漆的顏色，岩石的參數是大小、粗糙度和亂數種子。相同的參數一定得到相同的模型。
- **旋轉體。** 燈塔、浮標和許多火車零件使用 `lathe()`，把輪廓繞 Y 軸旋轉。
- **島嶼。** 島嶼使用沿海岸線排列的極座標網格。高度由三座山峰、分形雜訊和階梯狀的地形組成。草地、沙地和岩石的分界會切開三角形，所以邊界是平順的線條。
- **岩石。** 岩石是擾動後的橢球面點集的凸包。
- **擠出。** 海怪和海龍從基本的控制網格擠出部位，左右對稱。

### Metaball 和 marching cubes

程式位置：`src/core/MarchingCubes.cpp`、`src/game/InkDrops.cpp`。

海怪和海龍的墨汁是會融合的液體。每一顆球的場是 $f(d)=(1-d^2/R^2)^3$，$d\ge R$ 時等於 0，其中 $R$ 是球半徑的 1.75 倍。所有的場相加，等於 $(1-1/1.75^2)^3\approx0.3055$ 的地方就是表面，所以單獨一顆球的半徑維持不變，靠近的球會連在一起。

1. 把場會互相影響的球分成一組，每組有自己的格子。
2. 只計算球的範圍內的格點。
3. 依照格子的八個角在內或在外，得到 256 種情形之一，查表得到三角形。
4. 在格子的邊上做線性內插得到頂點。同一條邊的頂點由相鄰的格子共用。
5. 法線是場的梯度的反方向，所以表面平滑。

256 種情形的表在啟動時從立方體的六個面推導出來。同一個面有兩個對角在內時，一律當成分開，所以相鄰的格子之間不會有裂縫。一團墨汁有七顆球。海龍的每一顆墨汁炸彈也使用相同的方法。

### 細分等級的三角形數

各細分等級的三角形數（包含眼睛等不細分的零件）：

| 等級 | 海怪 | 海龍的頭 |
| --- | ---: | ---: |
| 0 | 2,744 | 4,248 |
| 1 | 3,716 | 5,892 |
| 2（預設） | 7,604 | 12,468 |
| 3 | 23,156 | 38,772 |

![Showcase 並排顯示海龍的四個等級](images/dragon-levels.jpg)

### Parametric instancing

程式位置：`src/core/ModelsNature.cpp`、`src/core/ModelsIsland.cpp`、`src/render/WorldRenderer.cpp`。

Parametric instancing 是一種建模方法：同一類物件只寫一個產生函式，每個成員只差幾個參數。

| 函式 | 參數 | 預設場景裡的成員 |
| --- | --- | --- |
| `models::island` | 半徑、高度、水下深度、平台大小、網格密度、種子 | 5 座島 |
| `models::lighthouse` | 高度、半徑、條紋數、顏色 | 2 座：高 34、紅白相間 7 段；高 24、藍白相間 3 段 |
| `models::palm` | 高度、傾斜、葉數、種子、精細度、L-system 的步數 | 8 種樹，共 83 棵 |
| `models::rock` | 大小、粗糙度、種子 | 6 種岩石，共 60 顆 |

`kPalmKinds` 和 `kRockKinds` 是樹和岩石的參數表，每一列產生一個網格。之後每一棵樹再得到自己的位置、方向、大小（0.8 到 1.25 倍）和明暗。擺放時會避開陡坡、燈塔和軌道。

這和 GPU instancing 不同。GPU instancing 是效能技巧：同一個網格用一次 draw call 畫出很多份，見第 24 節。這裡先用參數產生不同的網格，再用 GPU instancing 重複畫出每一種。

導覽的 ONE RULE, MANY SHAPES 把六座燈塔、六棵樹和六顆岩石排成三列，每個成員上方是它的參數。

![同一個函式產生的六棵棕櫚樹，上方是各自的參數](images/families.jpg)

### 參數化的島

一座島由半徑、高度、平台大小和亂數種子產生；燈塔由高度、半徑和條紋數產生；棕櫚樹由高度、傾斜、葉數和 L-system 的步數產生。導覽的 AN ISLAND FROM NUMBERS 會一邊改變這些數字，一邊重新產生模型。

![導覽中正在長出來的島，左上角是目前的參數](images/island.jpg)

## 17. 粒子系統

程式位置：`src/render/ParticleSystem.cpp`、`assets/shaders/particle.frag`。

粒子在 CPU 上模擬，最多 20,000 個，記憶體只在啟動時配置一次。每一步依重力和阻力更新：$v\leftarrow (v-g\,\Delta t)\,e^{-k\Delta t}$。所有粒子用一次 instanced draw call 繪製。

| 種類 | 用途 | 畫法 |
| --- | --- | --- |
| 煙團 | 蒸汽、水霧、爆炸 | 圓形的邊緣加上起伏，內部使用半球法線和分階上色。先快速膨脹，再縮小消失。 |
| 水滴 | 落水的水花 | 依速度拉長，飛得快的水滴有尖尾巴，落回水面時會激起真正的漣漪。水花的大小是 $s$ 時，水滴有 $64\sqrt{s}$ 顆，大小也只隨 $\sqrt{s}$ 增加，所以大水花是比較多的水滴，不是比較大的球。 |
| 火花 | 爆炸 | 使用加法混合，依速度拉長。 |
| 碎片 | 像素碎裂、寶箱和被射掉的墨汁 | 方形，分段縮小。 |

火花以外的粒子由遠到近排序。Fragment shader 自己比較場景深度，並在接近物件時淡出，所以煙團和地面的交界沒有明顯的切線。

## 18. 動畫

### 觸手的反向運動學

程式位置：`src/core/IkChain.cpp`、`src/game/Tentacle.cpp`、`src/game/BossFight.cpp`。

海龍發動大浪之前，前方的四條觸手會舉高，打在火車附近的鐵軌上。海龍吐墨汁炸彈時，其中兩條會抓住鐵軌。姿勢由 FABRIK（Aristidou 和 Lasenby，2011）求解。一條觸手從根部到末端有 25 節。每次迭代先把末端放到目標上，從末端往根部依固定長度拉回每個關節；再把根部放回原位，從根部往末端做一次。

- 每一節的長度固定，相鄰兩節的夾角有上限。超過上限時，方向會移到上限圓錐上最接近的位置。
- 目標超出長度時，觸手會朝目標伸直。
- 夾角的限制可能讓迭代卡住。這時改從一條圓弧重新開始。長度為 $L$、弦長為 $c$ 的圓弧，半張角 $x$ 滿足 $\sin x/x=c/L$，用二分法求出。

**選擇目標。** 程式沿著鐵軌每隔 2 單位檢查一個位置，選擇觸手伸得到、不在島上，而且火車不會剛好經過的地方。它也在拱起的觸手上取 8 個點，每一點都要高於地面，並離車廂 9 單位以上。火車開近時，觸手會抬高，讓火車從下方通過。

平常揮動的姿勢和打擊鐵軌之間的過渡，是移動求解的目標，不是混合兩條曲線，所以觸手的長度不會改變。姿勢依序通過兩個低通濾波器，所以觸手慢慢起步，也慢慢停下來。觸手的網格是沿曲線掃掠的圓形，截面方向使用 parallel transport，所以吸盤不會繞著觸手打轉。

遊戲中最多迭代 60 次。`test_ik` 用 1,000 個隨機目標測試 25 節的鏈條：60 次迭代之後，末端和目標的距離全部小於 0.11；迭代 400 次時，其中 984 個小於 0.05。

![導覽畫出觸手的關節（黃點）和目標（紅圈）](images/tentacles.jpg)

### 海龍的表情

程式位置：`src/game/BossFace.cpp`、`models::bossParts`。

海龍的頭分成頭骨、下巴、眼球、瞳孔、上下眼皮和眉毛。每一種心情是一組角度：下巴張開多少、眼皮的位置、眉毛的高度和傾斜、瞳孔的寬度。程式依照海龍的動作選擇心情，例如預告、吼叫、吐墨汁、攪動漩渦或疲累，再讓每個角度各自追上目標：

$$
v\leftarrow v+(v_{target}-v)\,(1-e^{-r\Delta t})
$$

$r$ 決定速度。下巴張開時 $r=9$，閉上時 $r=24$，所以咬合比張嘴快；眼皮是 10，眉毛是 8，瞳孔是 6，視線是 12。這個公式和每秒的畫面數無關。

眼睛會看著機槍所在的車廂，每 2 到 5 秒眨一次眼。弱點打開時，兩個瞳孔會繞圈，表示牠頭暈。進入第二和第三階段時，皮膚由藍色變成紫色，再變成深紅色。

![海龍的臉和前方的觸手](images/dragon.jpg)

### 飛魚群

程式位置：`src/game/FlyingFish.cpp`、`src/game/FishView.cpp`。

一群有 6 條飛魚。牠們依序跳出水面，每次飛行 1.5 秒、32 單位，相鄰兩條相差 0.17 秒，形成一條移動的弧線。

- **空中**使用拋物線。機槍的位置越高，跳得越高，玩家才看得清楚。
- **水下**使用 cubic Hermite 曲線。曲線的起點和終點使用入水和出水時的速度，所以方向不會突然改變。
- **位置。** 程式在未來 8 個時刻各試 40 個位置，計算火車開到那裡時，機槍能不能看見並瞄準整條弧線，也避開支架，再選擇最好的一個。
- **攻擊。** 跳過兩排之後，飛魚撲向火車。目標是火車維持目前速度時會到達的位置，所以衝刺或煞車都能躲開。

![飛魚依序跳出水面，形成一條弧線](images/double-score.jpg)

### 海鷗群

程式位置：`src/world/Flock.cpp`、`src/core/ModelsGull.cpp`。

36 隻海鷗使用 Reynolds 在 1987 年提出的 boids。每隻海鷗只看 36 單位以內的同伴，加速度由下列各項相加：

| 規則 | 加速度 |
| --- | --- |
| 分離 | $22\sum_j(1-d_j/13)\,\hat u_j$，只計算 13 單位以內的同伴，$\hat u_j$ 是遠離同伴的方向。 |
| 對齊 | $1.3\,(\bar v-v)$ |
| 凝聚 | $0.35\,(\bar x-x)$ |
| 集合點 | $0.35\,(g-x)$，長度上限是 11。集合點每 45 秒繞主島一圈。 |
| 維持速度 | $0.6\,(15-\lVert v\rVert)\,\hat v$ |

島嶼、燈塔、火車、海怪和海龍都是障礙物。閃避的力量另外計算，不會被其他規則抵消。水花、槍聲和爆炸會讓附近的海鷗受驚：對齊和凝聚的權重降低，並加上遠離危險的力量，3.5 秒後恢復。

身體朝著重力與轉彎加速度的合力傾斜。翅膀分成上臂和翼尖兩段，翼尖延後 1.2 弧度，所以翅膀往上抬時會彎曲。海鷗分成三個 instanced 模型，每個 pass 只用 3 次 draw call。

![海鷗群](images/gulls.jpg)

## 19. 遊戲規則和鏡頭

程式位置：`src/game/SeaTrainRules.cpp`（規則和計分）、`BossLogic.cpp`（海龍的行動）、`Difficulty.h`（三種難度的數值）。

規則不使用 OpenGL，只更新數值，並送出「事件」，例如命中、受傷或撿到道具。畫面、聲音和提示都由事件觸發。因此測試可以用電腦玩家（`AimBot`）玩完整局，不需要開啟視窗。

### 三幕

| 幕 | 內容 | 結束的條件 |
| --- | --- | --- |
| 1 | 海上有 10 個寶箱 | 全部拿到，或經過 34 秒 |
| 2 | 4 隻海怪；一群飛魚；4 隻海怪和一群飛魚 | 全部離開或被打倒 |
| 3 | 海龍 | 打倒海龍，或經過 130 秒 |

### 海龍的位置

海龍必須留在玩家打得到的地方。火車一直在前進，而且車頂會擋住槍管，所以機槍打不到太低的目標。

1. 海龍戰開始時，程式在海面上每隔 7 單位取一點，保留離軌道和島嶼適當距離的候選位置。
2. 假設火車維持目前的速度，在這次停留的期間取 13 個時刻，算出機槍的位置和方向。
3. 每個候選位置的成本包含距離（最好是 60 到 80 單位）、被島嶼擋住的時刻，以及海龍休息時，機槍能不能瞄準牠張開的嘴。最後一項的權重最大。
4. 選擇成本最低的位置。

海龍浮出後至少停留 10 秒。換位置能明顯降低成本時，牠才會潛入海中，再從新的位置浮出。

下表由 `test_boss_view` 量測，火車的速度是 24，每條軌道從三個起點各玩一場海龍戰：

| 軌道 | 滑鼠不動時，海龍在畫面裡 | 沒有被擋住 | 休息時打得到張開的嘴 |
| --- | ---: | ---: | ---: |
| `archipelago.txt` | 100 % | 95 % | 73 % |
| `sea_loop.txt` | 99 % | 98 % | 81 % |
| `figure8.txt` | 99 % | 89 % | 95 % |
| `uneven_flat.txt` | 99 % | 100 % | 92 % |
| `spiral.txt` | 100 % | 99 % | 45 % |

### 三種攻擊

海龍有三個階段，每少三分之一的血量就進入下一階段。第一階段使用大浪，第二階段加入墨汁炸彈，第三階段加入漩渦。新階段一定從新的攻擊開始。第二和第三階段不會連續兩次使用同一種攻擊。

**大浪。** 四條前方的觸手先打在鐵軌上，接著大浪沿著海面前進，打斷 24 單位長的軌道。程式把一個控制點往旁邊移開，玩家把它拖回原位，軌道就會接上。沒有修好時，缺口在 40 秒後自動恢復。

**墨汁炸彈。** 海龍用兩條觸手抓住鐵軌，一次吐出 6 顆。3 顆瞄準車廂，3 顆落在旁邊的海上。給定落點 $p$ 和飛行時間 $T$，初速是

$$
v=\frac{p-m}{T}+\left(0,\;\tfrac12gT,\;0\right),\qquad g=20,\quad T=2.7+0.12\,n
$$

$m$ 是嘴巴的位置，$n$ 是第幾顆，所以 6 顆依序落下。車廂的落點由模擬得到：程式複製一份火車，讓它維持目前的速度跑 $T$ 秒。因此玩家維持原速一定會被打中，煞車或衝刺就能躲開。落點用紅圈標示，紅圈的半徑 6 就是炸彈的範圍。

**漩渦。** 程式在火車前方尋找一塊離軌道 27 到 57 單位的水域，條件是機槍能瞄準中間的心臟。火車進入範圍之後，最多失去 82 % 的速度，並往漩渦的方向傾斜。射破心臟，或衝刺 0.3 秒，就能脫離；否則漩渦在 8.5 秒後關閉。

![墨汁炸彈的紅圈就是落點和範圍](images/bombs.jpg)

### 道具和評等

程式位置：`src/game/Bonuses.cpp`、`src/game/Rank.cpp`。

道具漂到機槍能打到的地方才會出現。修理包出現的機率是 $\min(1.6\,(1-h),\;0.85)$，$h$ 是火車的血量，血量高於 90 % 時是 0。

評等由三個數字決定：分數占目標的比例、命中率和剩下的血量。三項都達到標準才能得到該等級，所以等級由最弱的一項決定。標準列在[使用手冊](USER_MANUAL.md)第 5 節。海龍的血量歸零以後，還在空中的子彈和之後開的槍都不計入命中率，因為海龍碎裂的 5.5 秒裡沒有東西可以打。

### 追蹤鏡頭

程式位置：`src/game/ChaseCamera.cpp`。

鏡頭在機槍後方 13 單位、上方 8.5 單位，跟著火車的方向轉動，最快每秒 1.4 弧度，所以急轉彎時畫面不會甩動。準星離開畫面中間 0.17 弧度之後，鏡頭才會跟著準星轉。

海龍、弱點或需要修復的控制點出現時，鏡頭會慢慢轉過去，最快約每秒 0.96 弧度。玩家把準星移向另一側時，引導的強度以 $e^{-12t}$ 很快降到 0，所以玩家隨時都能取得控制權。鏡頭在進入隧道之前會降低，並留在隧道裡面；如果海龍在外面，鏡頭會改從山的上方通過。鏡頭和其他路段的鐵軌保持至少 4.5 單位，所以在垂直迴圈和螺旋軌道上不會穿過鐵軌。

### 難度、最高分和提示

三種難度和隱藏的 HELL（按住 `HARD` 按鈕）的數值都放在 `src/game/Difficulty.h` 的表格裡，規則和畫面讀取同一個表格。最高分和設定存在執行檔旁邊的文字檔，讀取時會略過損壞的行。

提示由 `src/game/Hints.cpp` 決定。每個提示有一個出現的條件，例如「附近有飛行中的墨汁」，也有一個完成的條件，例如「射掉一團墨汁」。同時符合多個條件時，只顯示最緊急的一個。

## 20. 選取和拖曳

程式位置：`src/core/Picking.cpp`。

Core profile 沒有 `GL_SELECT`。程式把滑鼠位置轉回世界座標的射線，再和控制點的包圍球求交，選擇最近的一個。再點一次重疊的控制點，會選取後面的另一個。

透視投影的一個像素在距離 $d$ 的寬度是 $2d/(P_{11}h)$，其中 $P_{11}$ 是投影矩陣的元素，$h$ 是視窗高度。控制點的半徑至少是 9 像素，所以拉遠之後仍然點得到。俯視視角的軌道、方向箭頭和編號圓盤用 2D 繪圖畫在場景上，大小以像素為單位。

拖曳時，射線和一個固定的平面求交。平常使用通過控制點的水平面；按住 Ctrl 時使用面向鏡頭的垂直平面，只取高度的變化。俯視時，垂直平面和視線平行，所以改用畫面上下方向的移動量。

### 復原和重做

程式位置：`src/world/TrackHistory.cpp`。

每一步儲存全部控制點和曲線種類，最多 200 步。沒有正在進行的編輯時，程式會比較目前的軌道和最後一步，不同才新增一步。因此一次拖曳只算一步，也不需要在每個編輯功能裡分別記錄。

## 21. 導覽和錄影

### 導覽

程式位置：`src/app/Tour.cpp`（播放）、`src/app/TourStops.cpp`（每一站的內容）、`src/app/TourCaption.cpp`（字幕）。測試：`tests/test_tour.cpp`。

每一站是一筆資料，包含標題、評分項目、長度、軌道、天氣、鏡頭路徑，以及在指定時間執行的開關動作。鏡頭路徑由關鍵位置組成，中間用 cubic Hermite 曲線內插。

開始導覽時，程式先記住軌道、火車、天氣和所有的開關，結束時全部恢復。每一站也都從預設值開始，所以可以從任何一站開始，左、右跳站的結果也相同。

遊戲相關的站由電腦玩家實際進行遊戲。程式在換站時快速模擬，直到想要的情況出現，例如觸手正在伸向鐵軌。

要增加一站，在 `TourStops.cpp` 加入一個函式，並放進站的清單就可以。

### 錄影

程式位置：`src/app/Recorder.cpp`。測試：`tests/test_recorder.cpp`。

錄影時不使用時鐘。每秒 60 張時，每一張剛好對應模擬的一步；每秒 30 張時，每一張對應兩步。電腦需要多少時間都不影響影片。

- 畫面先畫進指定大小的 framebuffer，所以不受視窗大小影響。
- 聲音不經過音效卡。同一個混音器依照相同的步數產生樣本，存成 `sound.wav`，所以聲音和畫面一定同步。
- 每一張圖先寫到結尾是 `.part` 的檔案，完成後才改名。因此中斷之後，`--continue` 可以從缺少的地方繼續。
- `--frames` 讓幾個程式各做一段。每個程式都從頭模擬，只跳過不屬於自己的畫面，所以接起來沒有差別。
- 最後呼叫 ffmpeg，轉成 H.264 和 AAC。

## 22. 聲音

程式位置：`src/core/Synth*.cpp`（合成）、`src/app/SoundTable.cpp`（每種聲音的音量和分組）、`src/app/Mixer.cpp`（混音）。測試：`tests/test_synth.cpp`。

所有聲音都在啟動時由程式合成，沒有音效檔。素材是正弦波、鋸齒波、濾波後的雜訊和包絡線。音樂由程式裡的音符表演奏，每一幕使用不同的段落，並在拍子上切換。雷聲由很多個先後到達的短脈衝組成，因為閃電的每一段離聽者的距離不同。海浪、雨、漩渦和大浪使用沒有接縫的循環，音量跟著雨勢和距離改變，所以大浪越靠近，滾動聲越大。

混音分成六組：音樂、環境、火車、機槍、生物和介面。

- **同時發聲的上限。** 每一組有自己的上限，例如機槍 6 個、生物 12 個。超過時，最不重要的聲音會淡出。
- **讓位（ducking）。** 重要的聲音出現時，其他組暫時變小。機槍射擊時，音樂降低 4 dB；海龍吼叫或爆炸時，音樂降低 8 dB、機槍降低 5 dB。
- **方向和距離。** 每個聲音依照位置計算左右聲道和音量。
- **限制器（limiter）。** 混音器提早一個區塊知道音量的峰值，先把音量調低，所以聲音不會破掉。

混音在另一個執行緒進行。遊戲透過沒有鎖的佇列送出指令，所以畫面變慢時聲音也不會中斷。

## 23. 一個 frame 的繪圖順序

程式位置：`App::render`、`App::renderScene`。

1. 處理輸入，依照經過的時間執行模擬步驟。
2. `WorldRenderer::build` 產生這個 frame 的繪圖清單。
3. 更新天空的 cubemap。雲在移動時，每個 frame 只畫一面，六個 frame 完成一次更新。
4. 下雨時，更新遮蔽貼圖。
5. 計算漣漪。
6. 更新遠處和近處的太陽陰影貼圖，以及車頭燈的陰影貼圖。
7. 更新高度圖和焦散，再繪製反射影像和折射影像。
8. 把不透明的場景和天空畫進 HDR framebuffer。第一張貼圖儲存線性 HDR 顏色，第二張儲存世界座標的法線。
9. 繪製水面。
10. 在樂園裡，先把沒有顏色的地方換成漫畫紙（[第 27 節](#27-失落的樂園)）。接著用深度和法線繪製描邊。
11. 繪製燈塔的光束、閃電和雨，再繪製粒子。描邊在粒子之前，所以煙會蓋住後方的線條。
12. 計算 bloom，再執行衝刺效果、tone mapping 和 sRGB 轉換。
13. 執行 FXAA，需要時放大到視窗的大小，最後加上 dithering。
14. 用視窗的解析度繪製面板或遊戲介面。

`Performance` 面板的長條圖和 `--benchmark` 使用相同的分段：`Ripple simulation`、`Shadow map`、`Waves and caustics`、`Reflection`、`Refraction`、`Main scene`、`Water surface`、`Particles and post`，面板另外顯示 `Panel`。

## 24. 效能

### 使用的技巧

| 技巧 | 作法 | 面板的開關 |
| --- | --- | --- |
| Instancing | 同一種樹、岩石、枕木、車輪和海鷗只用一次 draw call。 | `Instancing` |
| 視錐剔除 | 用包圍球測試 6 個平面。反射和折射 pass 另外測試 clip plane。 | `Frustum culling` |
| 細節層次（LOD） | 每種棕櫚樹都有精細和簡單兩種模型（720 到 1,248 和 204 到 348 個三角形），距離鏡頭約 130 單位時切換。變近和變遠的界線相差 16 單位，所以樹不會在邊界上閃爍。 | `Level of detail` |
| 自適應取樣 | 見第 8 節。 | `Adaptive rails` |
| 靜態陰影快取 | 連續 20 個 frame 沒有改變的物件，只畫進另一張深度貼圖一次。之後每個 frame 複製這張貼圖，再加上移動中的物件。遠處和近處的陰影貼圖各有一張快取。 | `Cached static shadows` |
| 略過深水 | 水面不透明，所以鏡頭高於水面 8 單位時，主畫面不畫水面下 8 單位以下的部分。折射 pass 仍然會畫。 | `Skip deep water` |
| 水面網格分塊剔除 | 352×352 格的水面分成 22×22 塊，只畫視錐內的部分。 | `Water tile culling` |
| 半解析度反射 | 反射影像只有四分之一的像素。 | `Half-size reflection` |
| 焦散降頻 | 焦散每秒更新約 30 次，和高度圖的速度相同。鏡頭移到新的範圍時會提早更新。 | `Caustics at 30 Hz` |
| 非均勻水面網格 | 靠近原點的格子較小，遠方的格子較大。 | 沒有開關 |

### 三種畫質

程式位置：`src/render/Quality.cpp`。每種畫質是一組數值（`RenderBudget`），不會改變使用者在面板上的開關。

| 項目 | Low | Medium | High |
| --- | --- | --- | --- |
| 畫面最多 | 1280×720 | 1920×1080 | 和視窗相同 |
| 太陽的陰影貼圖（兩張） | 1024×1024 | 2048×2048 | 2048×2048 |
| 陰影邊緣的取樣 | 2×2 | 2×2 | 3×3 |
| 岩壁視差的步數 | 40 % | 70 % | 100 %（10 到 44 步） |
| 水下的畫面 | 一半大小 | 一半大小 | 完整大小 |
| 反射和折射影像的材質計算 | 最簡單 | 最簡單 | 完整 |
| 海面網格 | 224×224 | 352×352 | 352×352 |
| 焦散貼圖／光線網格 | 512／144 | 1024／288 | 1024／288 |
| 天空 cubemap 的一面 | 256 | 512 | 512 |

描邊、網點、光暈、粒子、雨和生物在三種畫質都相同，所以畫風不會改變。

第一次啟動時，標題畫面會從 High 開始量測，每一種先暖機 0.6 秒，再量測到 1.5 秒。每張畫面不超過 12 毫秒就使用這種畫質，否則試下一種。

### 動態解析度

顯示器每 16.7 毫秒需要一張畫面。`DynamicResolution` 把最近 16 張畫面的 GPU 時間取平均，最慢的八分之一不計算，避免偶發的停頓影響判斷。

- 平均超過 15.5 毫秒時，解析度直接降到預估低於 13.5 毫秒的那一級。五級是 100 %、90 %、80 %、70 % 和 60 %（單邊的長度）。工作量依照像素的數量估計。
- 連續 4 秒都有足夠的餘裕時，才升高一級。升高之後很快又太慢，下一次就要等兩倍的時間，最長 60 秒。這樣畫面不會來回跳動。

較小的畫面用 Catmull-Rom 濾波放大到視窗大小，結果限制在鄰近四個像素的範圍內，所以邊緣不會出現光暈。面板和文字在放大之後才畫，永遠是完整的解析度。

### 量測方法

執行 `SeaTrain --benchmark`，或在 `Performance` 觀察即時的數字。程式位置是 `App::runBenchmark`、`src/app/Benchmark.cpp`、`src/render/GpuTimer.cpp` 和 `src/render/PerformanceTricks.cpp`。

- 第一張表共 12 輪：全部開啟、每次關閉一項（9 輪）、全部關閉、再次全部開啟。第二張表比較三種畫質。每一輪使用相同的場景和鏡頭路徑，並關閉垂直同步。
- GPU 時間使用 `GL_TIME_ELAPSED` 查詢。查詢放進佇列，結果準備好才讀取，所以 CPU 不需要等待 GPU。
- 第一張表的最後一輪重複第一輪，兩者的差距就是量測誤差。
- 報告的最後一句寫出這台電腦能達到每秒 60 張的最好畫質。

### 量測結果

下表的 draw call 數和三角形數是每張畫面的平均值，包含所有的 pass。執行的命令是 `SeaTrain --benchmark --frames 8 --size 640 360`。

| 設定 | Draw call | 三角形 |
| --- | ---: | ---: |
| 全部開啟 | 236 | 1,292,701 |
| 關閉 `Instancing` | 1,043 | 963,786 |
| 關閉 `Frustum culling` | 260 | 1,483,840 |
| 關閉 `Level of detail` | 190 | 1,415,985 |
| 關閉 `Adaptive rails` | 236 | 1,395,489 |
| 關閉 `Cached static shadows` | 248 | 1,391,788 |
| 關閉 `Water tile culling` | 236 | 1,422,887 |
| 全部關閉 | 2,946 | 2,091,047 |

- 第二次「全部開啟」是 231 次 draw call 和 1,275,988 個三角形，和第一次相差大約 1 % 到 2 %。比這更小的差距沒有意義。
- `Instancing` 減少的是 CPU 呼叫 OpenGL 的次數。關閉時三角形反而比較少，因為每棵樹分開繪製，也分開剔除；使用 instancing 時，整群樹一起畫。
- `Skip deep water`、`Half-size reflection` 和 `Caustics at 30 Hz` 減少的是像素和更新的次數，不會出現在這張表，只能從 GPU 時間看出來。

GPU 時間取決於電腦，所以這裡不列出。請在示範用的電腦上執行 `SeaTrain --benchmark`，或連按兩下 `benchmark.bat`，報告會列出每一輪和每個 pass 的毫秒數。
## 25. 自動測試

執行 `ctest --test-dir build/release --output-on-failure`。Windows 使用 `ctest --test-dir build/vs2022 -C Release --output-on-failure`。

一共有 54 個測試，執行時都不會出現視窗。`test_park_opening` 和 `test_park_battle` 需要 OpenGL，所以會建立一個隱藏的視窗；電腦沒有螢幕或 OpenGL 時，會略過需要它的部分。GitHub Actions 會在 Windows 上用 Visual Studio 2022 建置 Debug 和 Release，執行全部測試，再實際啟動程式並儲存幾張圖片。

| 範圍 | 測試 | 檢查的內容 |
| --- | --- | --- |
| 軌道 | `test_track`、`test_assets`、`test_supports` | 弧長、連續性、座標框架、插入迴圈、取樣誤差、每個軌道檔的彎道半徑，以及支架不擋住火車。 |
| 畫軌道 | `test_curve_fit`、`test_sketch` | 擬合的誤差，以及手繪線產生的軌道是否能行駛。 |
| 火車 | `test_train`、`test_trainparts` | 車廂間距、重力、車輪轉角和連桿長度。 |
| 模型 | `test_models`、`test_tunnel`、`test_marching_cubes` | 網格封閉、面的方向和隧道的淨空。 |
| 動畫 | `test_ik`、`test_flock`、`test_fish`、`test_boss_face`、`test_boats` | 觸手的長度和角度上限、海鷗不穿過地形、飛魚的路徑、海龍的眼睛大多張開，以及船不碰到軌道和島嶼。 |
| 水面和天氣 | `test_water`、`test_focus`、`test_weather`、`test_beam`、`test_whirlpool` | 浪高、焦散的範圍、閃電的間隔、光束和漩渦的位置。 |
| 鏡頭 | `test_camera`、`test_chase_camera` | 鏡頭不低於地面，追蹤鏡頭能通過隧道。 |
| 編輯器 | `test_picking`、`test_editor`、`test_stickers` | 選取、復原和重做、量測報表，以及貼紙的裁切、拖曳和存檔。 |
| 遊戲 | `test_game`、`test_boss`、`test_boss_view`、`test_round`、`test_ink_bombs`、`test_bonus`、`test_rank`、`test_hints`、`test_pointer` | 規則、海龍的位置和攻擊、道具、評等、提示、滑鼠瞄準，以及用電腦玩家玩完整局。 |
| 樂園的設施 | `test_park_Rockets`、`test_park_PirateShip`、`test_park_FerrisWheel`、`test_park_Coaster`、`test_park_GhostHouse`、`test_park_InkCircle`、`test_park_Dragon`、`test_park_hell` | 電腦玩家能完成三個回合、不操作會失去愛心或分數很低、扣愛心時真的有東西碰到玩家，以及模型不互相穿過。 |
| 樂園的其他部分 | `test_park_route`、`test_park_journey`、`test_park_solid`、`test_park_opening`、`test_park_battle` | 每一種設施組合的鐵路、路程的時間和墨水、碰撞方塊、開場動畫，以及最後一戰。 |
| 程式 | `test_settings`、`test_quality`、`test_pacer`、`test_keys`、`test_tour`、`test_recorder` | 設定檔、動態解析度、58 到 240 Hz 的螢幕上每張畫面前進的時間、Windows 不攔截遊戲的按鍵、導覽的每一站，以及錄影的時間和分工。 |
| 聲音 | `test_synth` | 合成的聲音不會破音，音量在限制之內。 |

## 26. 已知限制

### 水面和光影

- 水面不會反射或折射粒子。
- 反射和折射使用螢幕空間的近似。被擋住或在畫面外的物件不會出現，畫面邊緣可能稍微失真。
- 波動方程式沒有考慮島嶼，漣漪會穿過陸地。漂浮的物件只跟著正弦波起伏，不會跟著漣漪移動。
- 焦散只出現在鏡頭附近，最遠是 128 單位。所有深度共用深度 7 的聚焦結果，所以很淺或很深的地方，亮紋的銳利程度只是近似。
- 遠處的陰影範圍依啟動時的場景設定。軌道拉到五座島之外時，那裡可能沒有陰影。海鷗沒有陰影。
- 寫實風格只改變光照和材質，模型仍然是卡通造型。
- 視差只改變岩壁裡面的樣子，岩壁的輪廓仍然是平滑的拱形。
- 軌道低於 10 單位時，大浪的浪峰會穿過火車。

### 軌道和模型

- 兩個轉向架之間的軌道半徑太小時，車廂無法保持剛性，會改用弧長距離。
- 動輪固定在火車頭的車身上，不會像轉向架一樣轉向，所以在急彎中會稍微偏離鐵軌。
- 程式不會檢查使用者用控制點編輯的軌道是否和自己相交。插入的迴圈也不會避開地形。
- 軌道彼此太近時，可能有一段找不到放支架的位置。
- `Interpolating` 使用均勻的參數。控制點的間距差異很大時，曲線會往外甩。
- 貼紙只能貼在車身上，不能貼在車輪、連桿和乘客身上。半透明的像素會變成完全透明或完全不透明。
- 棕櫚樹和岩石的群組不會逐一剔除，岩石也沒有依距離降低細節（LOD）。

### 遊戲

- 很短的軌道沒有空間打開漩渦，例如 `loop0.txt` 和 `reset.txt`。海龍會改用其他攻擊。
- 在 `spiral.txt` 上，軌道的高度變化很大，海龍休息時，機槍大約只有一半的時間打得到牠張開的嘴。
- 難度的數值由電腦玩家測試，不等於真人的感受。

## 27. 失落的樂園

程式位置：`src/park`。

![地圖：選好三個設施，程式規劃出經過它們的鐵路](images/park-map.jpg)

「失落的樂園」（THE LOST PARK）是另一個遊戲模式。海龍喝光了樂園的顏色，玩家開火車到各個設施，贏得遊戲，把顏色帶回來。流程由 `ParkMode` 管理：

1. 地圖。選擇一到三個設施，程式規劃一條鐵路。
2. 路程（`Journey`）。火車開到下一站，沿路收集墨水。墨水收滿時，下一個設施多一顆愛心。路程有四種：傾斜火車收集瓶子並跳過木桶、用滑鼠替灰色的燈籠上色、點擊海鷗、衝刺穿過圓環。去城堡的路上一定是最後一種。
3. 設施。三個回合，愛心用完就失敗。
4. 至少修好三個設施之後，可以挑戰海龍的城堡。
5. 贏了城堡，海龍逃到鐵路上，進入最後一戰（`LastBattle`）。

`--park` 直接打開地圖，`--park NAME` 直接進入一個項目。`NAME` 是 `rockets`、`ship`、`wheel`、`coaster`、`ghosts`、`circle`、`dragon`、`battle` 或 `intro`。

### 設施的結構

程式位置：`src/park/Attraction.h`。

每個設施是一個繼承 `Attraction` 的類別，有自己的操作和三個回合：

![六個設施，由左到右、由上到下：火箭靶場、海盜船、摩天輪、失控的雲霄飛車、鬼屋、墨水圈](images/park-rides.jpg)

| 參數 | 設施 | 三個回合 |
| --- | --- | --- |
| `rockets` | ROCKET RANGE | CHAIN SALVO、WHAT'S INSIDE?、THE BIG ONE |
| `ship` | PIRATE SHIP | HEAVE HO!、ALL HANDS ON DECK、SHIP AWAY! |
| `wheel` | FERRIS WHEEL | RAINING PASSENGERS、WRONG COLOUR!、RUNAWAY WHEEL |
| `coaster` | RUNAWAY COASTER | NO BRAKEMAN!、LOW BRIDGE!、LEAP OF FAITH! |
| `ghosts` | GHOST HOUSE | LIGHTS OUT、DON'T BLINK、THE HOST |
| `circle` | INK CIRCLE | ROUND UP、DRAW THE LINE、LIVING PICTURE |
| `dragon` | THE DRAGON（海龍的城堡） | WAKE IT UP、IT DRINKS THE LIGHT、THE WHOLE PARK |

- `ParkMode` 對每個回合呼叫 `begin()`，再每一步呼叫 `update()`，直到 `over()` 是 `true`。`quality()` 回傳 0 到 1 的表現，0.5 以上是兩顆星，0.8 以上是三顆星。
- `addBuilding()` 畫建築物，參數 `restored` 從 0 的廢墟到 1 的完整設施。`addActors()` 畫回合裡的角色。`shot()` 決定鏡頭。
- 設施透過 `Stage` 取得場景、亂數、難度和自己的位置。`Stage::pad` 是設施的座標系，所以設施的程式都用自己的座標，放在哪裡都可以。
- 規則不直接播放特效，而是呼叫 `Fx`，例如 `slowMotion`、`shake`、`hurt` 和 `sound`。`Fx` 的函式預設是空的，所以測試不需要畫面和聲音。

難度只改變數值。設施用 `stage.pick(easy, normal, hard, hell)` 選出其中一個數值（省略最後一個時，HELL 使用 Hard 的數值），例如反應的時間、同時出現的敵人數量。一般設施有 3 顆愛心，海龍的城堡有 5 顆；Easy 多一顆，連續輸兩次以後也多一顆。

### 規劃鐵路

程式位置：`src/park/Route.cpp`。測試：`tests/test_park_route.cpp`。

設施的位置固定，但是鐵路依照玩家的選擇產生。火車要依序經過每一站，兩站之間最好是 800 單位（大約 25 秒），而且不能穿過任何設施。

1. **兩站之間的走法。** 在間隔 95 單位的格點上，選出 0 到 2 個中途點（只選一個設施時是 2 或 3 個）。每一種走法的成本包含長度和目標的差距、急彎、太靠近設施，以及經過設施後方的畫面。每一對車站保留成本最低的 12 種（只選一個設施時是 36 種）。
2. **組合。** 把各段的走法兩兩相接，再加上路線交叉、共用中途點，以及進站方向的成本。鐵路應該從設施旁邊經過，而不是朝著它開。
3. **變成軌道。** 用平滑的封閉曲線通過這些點，再交給[第 9 節](#9-用滑鼠畫軌道)的 `sketch::trackAlong`，得到 B-spline 控制點、高度、傾斜和交叉的地方。
4. **檢查。** 沿著完成的軌道每隔 3 單位取一點，找出每一站停車的位置，再計算真正的成本。最多試 18 種組合，成本低於 15 就停止，否則使用最好的一種。

規劃在另一個執行緒進行（`std::async`），所以地圖不會停頓。玩家在規劃時改變選擇，程式會再規劃一次。

測試檢查全部 157 種選擇（包含順序）。鐵路離每個停車點最多 14 單位，離每個設施的中心至少 26 單位，兩站之間是 726 到 948 單位，平均 810 單位。

最後一戰使用另一條固定的路線，是通過樂園中間的一圈（`RoutePlanner::lastRide`）。

### 沒有顏色的世界

程式位置：`assets/shaders/post_page.frag`、`PostProcess::drawPage`、`ParkMode::updateLook`。

樂園一開始是一張沒有上色的漫畫。這個效果是一個全螢幕的 pass，在描邊和粒子之前執行，所以墨線、煙和碎片保留原來的樣子。

Shader 用深度把每個像素還原成世界座標 $P$。有顏色的地方是海面上的許多圓，每個圓有中心 $c_i$ 和半徑 $r_i$：

$$
d=\max_i\bigl(r_i-\lVert P_{xz}-c_i\rVert\bigr)+n(P_{xz})
$$

$n$ 是兩層雜訊，讓邊緣像暈開的墨水。$d>0$ 的地方保留顏色，$d$ 在 0 到 1.2 之間漸變，外側再加一圈深色的邊。天空沒有世界座標，所以改用視線的高度：修好的設施越多，顏色從地平線爬得越高。

沒有顏色的地方依照亮度分成紙、網點和墨色。寫實畫風沒有描邊，所以改成老照片的色調。

| 來源 | 圓的半徑 |
| --- | --- |
| 修好的設施 | 62，用約 1.8 秒張開 |
| 正在玩、還沒修好的設施 | 40，海龍的城堡是 70 |
| 火車經過的海面 | 24 到 44，墨水越多越大，每 30 單位留下一個 |
| 路上經過的景物 | 景物的大小加 13 |

Shader 一次最多接受 96 個圓。路程中只送出離鏡頭目標最近的，地圖上則從整條路徑中平均挑選。打敗海龍後，圓從海龍沉沒的位置擴大，整個世界恢復顏色。

同一個 shader 的 `uPage` 可以讓整張畫面暫時變成漫畫頁，例如 INK CIRCLE 裡時間停住的時候。

`post_final.frag` 另外有三種效果，四種畫風都能使用：

- **黑夜。** 畫面變暗，只留下一圈燈光，光的邊緣由網點組成。GHOST HOUSE 的燈光跟著滑鼠。
- **衝擊畫面。** 亮的地方變成紙色，暗的地方變成黑色，明顯的紅色保留。它只出現 0.05 到 0.22 秒。
- **閃光。** 混合一個顏色，再淡出。

### 時間

程式位置：`ParkMode::LiveFx`、`App::updatePlayMode`。

程式把時間分成玩家的時間和世界的時間。每一步的世界時間是 $\Delta t'=k\,\Delta t$。火車、海浪、粒子和設施使用 $\Delta t'$，鏡頭、介面、震動和提示使用 $\Delta t$。

- **慢動作。** `slowMotion(scale, seconds)` 設定 $k$，範圍是 0.05 到 1。時間到了以後，$k$ 以每秒 3.5 的速度回到 1。
- **停格。** `hitStop(seconds)` 讓 $k=0$，最多 0.2 秒，用來強調命中。停格時按下的按鍵會保留到下一步，不會遺失。

INK CIRCLE 在玩家畫線時放慢世界，第一回合只剩 0.05 倍，幾乎停住。RUNAWAY COASTER 飛越缺口時，兩節車廂不使用軌道的座標框架，而是由程式直接指定姿勢（`Train::loose`）：位置是起跳點和落地點之間的 cubic Hermite 曲線，翻滾時繞著車身的中心轉動。

### 碰撞

程式位置：`src/park/Solid.cpp`。測試：`tests/test_park_solid.cpp`。

`Solid` 是可以旋轉的方盒。兩個方盒用分離軸定理判斷：檢查兩邊各 3 個面的方向，以及邊和邊外積的 9 個方向，只要有一個方向能把兩者分開，就沒有碰到。方盒和球用球心到方盒的最短距離判斷。

`trainSolids()` 替每節車廂產生一個方盒，會跟著車廂傾斜。路上的瓶子和木桶、RUNAWAY COASTER 的障礙物都用它判斷，所以傾斜車身真的可以躲開障礙。目標是只有畫面上真的碰到時才扣愛心。

### 最後一戰

![最後一戰：海龍追著火車，發亮的圈是弱點](images/park-battle.jpg)

程式位置：`src/park/LastBattle.cpp`、`src/park/Rescue.cpp`。

最後一戰使用[第 19 節](#19-遊戲規則和鏡頭)海龍戰的規則（`SeaTrainRules`、`BossFight`），在樂園中間的鐵路上進行。設施的位置記在 `World::buildings`，所以海龍、炸彈和漩渦會避開它們，子彈也打不穿。

`Rescue` 管理設施的幫忙。量表隨時間和命中增加，滿了以後按空白鍵，修好的設施依固定的順序輪流出場：

| 設施 | 效果 |
| --- | --- |
| ROCKET RANGE、PIRATE SHIP | 5 枚火箭或 6 顆砲彈，每一發扣海龍 2 % 的血量，最後一發讓弱點打開 6 秒 |
| FERRIS WHEEL | 三個車廂繞著火車，各擋下一顆炸彈，並修理火車 |
| RUNAWAY COASTER | 10 秒內衝刺不消耗能量，斷掉的鐵軌自動接上 |
| GHOST HOUSE、INK CIRCLE | 定住海龍 5.5 秒，嘴巴張開 |

攻擊和定住海龍的幫忙會等海龍浮出海面才開始，另外兩種立刻開始。軌道斷掉時，世界變慢（Normal 是 0.77 倍），玩家有比較多時間拖曳控制點。

| 項目 | Easy | Normal | Hard |
| --- | ---: | ---: | ---: |
| 海龍的血量 | 30 | 47 | 60 |
| 時間限制（秒） | 260 | 220 | 197 |
| 量表自己充滿的時間（秒） | 20 | 24 | 30 |
| 打掉一顆墨汁炸彈的子彈數 | 1 | 3 | 4 |

最後一擊使用停格、衝擊畫面和 0.12 倍的慢動作，接著修好的設施輪流向下沉的海龍開火。

### 開場動畫

程式位置：`src/park/Opening.cpp`。測試：`tests/test_park_opening.cpp`。

開場動畫長 32 秒，有 12 個場景，全部用遊戲的模型和 shader 即時畫出來。程式每次執行時，第一次從標題畫面進入樂園會自動播放。按滑鼠左鍵、空白鍵或 Esc 可以略過，在地圖上按 `STORY` 可以重看。

鏡頭的位置依照設施、島嶼和鐵路的位置計算。程式從想要的角度開始，往兩側尋找，直到視線不被島、其他設施或鐵軌擋住。海龍吸走顏色的畫面使用同一個 `post_page.frag`，只是圓往海龍的方向縮小。結束時，鏡頭直接升到地圖的位置。

### 用電腦玩家測試

程式位置：`tests/park_player.h`、`tests/park_clip.h`。

每個設施有一個 `autoplay()`，從畫面看得到的資訊決定按鍵。`playRide()` 用它玩完三個回合，不需要視窗。測試也使用其他玩家：

- **不操作的人。** 表現必須很差，但是每個回合仍然會結束。
- **亂按的人。** 不能靠亂按得到好成績。
- **像真人的玩家。** `personPlaying()` 把好玩家的輸入延後，讓滑鼠晃動，偶爾放開按鍵：

| 玩家 | 延遲（秒） | 滑鼠的誤差 | 放開按鍵的時間 |
| --- | ---: | ---: | ---: |
| `kSkilled` | 0.05 | 4 | 2 % |
| `kAverage` | 0.12 | 9 | 7 % |
| `kBeginner` | 0.25 | 18 | 15 % |

滑鼠誤差的單位是畫面高度的 1/720。`standing()` 讓同一種玩家玩很多場，算出平均失去的愛心，用來調整難度。

`park_clip.h` 計算兩個網格互相插入多深。測試用它確認角色不會穿過建築物。扣愛心的那一刻，測試也會檢查畫面上真的有東西碰到玩家。

`test_park_battle` 玩完城堡和最後一戰，也檢查輸掉、重試和中途離開。離開以後，軌道、火車和天氣要和進入之前相同。
