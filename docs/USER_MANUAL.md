# 海上列車使用手冊

「海上列車」是一個漫畫風格的海上雲霄飛車程式。導覽會自己播放，依序介紹每一項技術。編輯模式可以設計軌道、駕駛火車，並調整水面、天氣和畫面效果。遊戲模式可以駕駛火車收集寶物、打海怪，最後迎戰海龍。

技術原理請看[技術文件](TECHNICAL.md)，程式架構請看[架構說明](ARCHITECTURE.md)。

![遊戲的第三幕：海龍在軌道旁邊打開漩渦](images/whirlpool.jpg)

如果時間不多，請先做這三件事：

1. 啟動程式，在標題畫面按 **T**。導覽大約 3 分鐘，會展示所有的評分項目。
2. 回到標題畫面，按 **Enter** 玩一局。
3. 按 **Tab** 進入編輯模式（遊戲進行中要按兩次），再按 **K**，用滑鼠畫一條自己的軌道。

## 1. 建置與啟動

顯示卡和驅動程式必須支援 OpenGL 4.1 core。

### 直接執行

繳交檔案的 `Program` 資料夾裡有編譯好的 Windows 程式，也可以從 GitHub Actions 的 `build` 執行結果下載 `SeaTrain-windows`。程式不需要安裝：

1. 把壓縮檔全部解壓縮。`SeaTrain.exe` 和 `assets` 資料夾必須放在一起。
2. 執行 `SeaTrain.exe`。
3. 程式沒有數位簽章，所以第一次執行時，Windows 可能會顯示警告視窗。請按「其他資訊」，再按「仍要執行」。

### 在 Windows 建置

所有函式庫的原始碼都附在 `third_party/`，建置時不需要連網，也不需要另外安裝函式庫。

需要 Visual Studio 2022（含「使用 C++ 的桌面開發」）和 CMake 3.21 以上。在專案的根目錄執行：

```
cmake --preset vs2022
cmake --build --preset vs2022-release
build\vs2022\Release\SeaTrain.exe
```

建置之後，也可以用 Visual Studio 開啟 `build/vs2022/SeaTrain.sln`，把組態切換成 Release 再執行。Debug 組態會慢很多。

電腦有兩張顯示卡時，程式會要求使用比較快的那一張。

### 在 Linux 建置

需要 X11 和 OpenGL 的開發套件（Ubuntu 是 `xorg-dev` 和 `libgl-dev`）。

```
cmake --preset release
cmake --build --preset release
./build/release/SeaTrain
```

### 複製到別台電腦

請複製 `SeaTrain.exe` 和同一個資料夾裡的 `assets` 資料夾，兩者必須放在一起。建置程序會自動把 `assets` 複製到執行檔旁邊。

程式依序在三個地方尋找 `assets`：建置時的原始碼資料夾、執行檔旁邊、目前的資料夾。因此在開發的電腦上，存檔會寫進原始碼的 `assets/tracks`。

### 命令列參數

沒有參數時，程式從標題畫面開始。`SeaTrain --help` 會列出所有參數。

| 參數 | 作用 |
| --- | --- |
| `--title` | 從標題畫面開始。這是預設值。 |
| `--edit` | 直接進入編輯模式。 |
| `--play` | 跳過標題畫面，以 Normal 難度開始遊戲。 |
| `--tour [站]` | 從導覽的指定站開始。沒有指定時從第 1 站開始。 |
| `--cut short`、`--cut full` | 選擇導覽的長度。`short` 是 166 秒的短版，適合錄影；`full` 是全部（預設）。 |
| `--size 寬 高` | 設定視窗大小，兩個數字都至少是 64。預設是 1280×720。 |
| `--view world`、`--view top`、`--view train` | 設定編輯模式的視角。 |
| `--track 檔案` | 載入 `assets/tracks` 裡的軌道檔。 |
| `--weather sunset`、`--weather dusk`、`--weather storm` | 設定天氣。 |
| `--no-ui` | 不顯示面板、控制點和文字，適合截圖。 |
| `--decorate` | 直接進入編輯模式，並開始貼貼紙。 |
| `--stickers 檔案` | 使用這個檔案裡的貼紙。截圖和錄影也會顯示。 |

使用 `--view`、`--no-ui`、`--screenshot` 或 `--benchmark` 時，如果沒有指定從哪裡開始，程式會直接進入編輯模式。截圖和錄影的參數在[第 9 節](#9-截圖和錄影)，量測的參數在[第 10 節](#10-畫質和效能)。

## 2. 標題畫面和設定

![標題畫面](images/title.jpg)

| 操作 | 作用 |
| --- | --- |
| 左、右方向鍵，或點選 `EASY`、`NORMAL`、`HARD` | 選擇難度。按鈕下方顯示這個難度的最高分。 |
| Enter、空白鍵，或點選 `START (Enter)` | 開始遊戲。遊戲會使用你目前編輯的軌道。 |
| T，或點選 `TOUR (T)` | 播放導覽。 |
| Tab、Esc，或點選 `EDIT TRACK (Tab)` | 進入編輯模式。 |
| 點選 `SETTINGS` | 開啟設定頁。 |
| 點選 `QUIT` | 結束程式。 |

第一次啟動時，程式會在標題畫面量測速度，再選擇適合這台電腦的畫質。右下角會顯示 `Quality: ... (chosen for this computer)`。之後會記住你的選擇。

任何時候都可以按 F11 切換全螢幕。

### 設定頁

設定頁可以從標題畫面或遊戲的暫停選單開啟。上、下方向鍵選擇項目，左、右方向鍵改變數值，Esc 回到上一頁。也可以全部用滑鼠操作。

| 項目 | 作用 |
| --- | --- |
| `QUALITY` | 畫質：`LOW`、`MEDIUM`、`HIGH`。 |
| `STYLE` | 畫風：`COMIC`（漫畫，預設）、`REAL`（寫實）、`PENCIL`（色鉛筆）、`PRINT`（浮世繪版畫）。只改變畫面，不影響玩法。 |
| `DYNAMIC RESOLUTION` | 開啟時，顯示卡來不及每秒畫 60 張，程式就會暫時降低解析度。文字和選單維持清晰。 |
| `FULL SCREEN (F11)` | 切換全螢幕。 |
| `VOLUME`、`MUSIC`、`EFFECTS` | 調整總音量、音樂和音效。 |
| `MOUSE SPEED` | 調整瞄準的速度，範圍是 20 % 到 200 %。 |
| `LIGHTNING FLASHES` | 開關閃電。對閃光敏感的人請關閉。 |
| `SHOW HINTS` | 開關遊戲中的提示。玩完第一局之後會自動關閉。 |
| `BACK (Esc)` | 回到上一頁。 |

![設定頁](images/settings.jpg)

## 3. 導覽

導覽是給老師和同學看的介紹。程式會自己移動鏡頭、切換軌道和天氣，並依序開關每一項技術，讓你比較開啟和關閉的差別。畫面左上角顯示目前切換了什麼，右上角顯示對應的評分項目。

開始導覽有三種方式：在標題畫面按 T、按編輯面板的 `Guided tour`，或使用參數 `--tour`。

| 按鍵 | 作用 |
| --- | --- |
| 空白鍵、右方向鍵 | 跳到下一站。 |
| 左方向鍵 | 回到上一站。 |
| P | 停在目前的畫面，再按一次繼續。停住時，右鍵拖曳可以旋轉鏡頭，滾輪可以縮放。 |
| Esc | 結束導覽。 |

導覽結束後，軌道、天氣和所有開關都會恢復成導覽之前的樣子。

![導覽的第 2 站：同樣的控制點，四種曲線](images/tour.jpg)

完整的導覽有 22 站，大約 185 秒。下表依照播放的順序列出每一站，第一列是第 1 站。

| 畫面上的標題 | 評分項目 | 內容 | 自動切換的開關 |
| --- | --- | --- | --- |
| GUIDED TOUR | Artistic Points | 開場。所有的模型、貼圖和聲音都由程式產生。 | |
| FOUR KINDS OF SPLINES | Basic Spline System | 加入並拖曳一個控制點，再用同樣的控制點比較四種曲線。 | `Curve` |
| EVEN SPEED BY ARC LENGTH | Basic Spline System | 控制點的間距很不平均，但火車的速度固定。 | `Arc length` |
| WHEELS AND GRAVITY | Basic Spline System、Animation Techniques | 轉向架貼著軌道；下坡時火車加速，乘客舉起雙手。 | `Gravity` |
| DRAW YOUR OWN TRACK | Something cool | 用滑鼠畫一條線，線會變成平滑的軌道。 | `Draw a track (K)` |
| THREE KINDS OF WAVES | Water Surface | 從平靜的海面開始，依序加上三種波。 | `Sine waves`、`Height map`、`Wave equation` |
| REFLECTION AND REFRACTION | Water Surface | 水面反射島嶼，並透出水下的沙灘。 | `Scene reflection`、`Scene refraction`、`Caustics` |
| A HOLE IN THE SEA | Water Surface | 海面凹成漩渦，中間有一顆跳動的心臟。 | `Open a whirlpool` |
| DRAWN LIKE A COMIC | Non-Photorealistic Rendering | 依序加上色階、網點、描邊和速度線。 | `Flat bands`、`Halftone dots`、`Ink outline` |
| ROCK WITH DEPTH | Very Advanced Texturing | 隧道的牆是平的，貼圖讓它看起來凹凸不平。 | `Headlight`、`Rock normal map`、`Parallax rock` |
| PIXELS, INK AND GLOW | Really cool shaders | 融合的墨汁、碎成方塊的海怪、天空和光暈。 | `Shatter`、`Bloom` |
| SAME PICTURE, LESS WORK | Hack Rendering and Performance Tricks | 逐一開啟九種效能技巧，觀察 draw call 和三角形的數量。 | `Performance` 的 9 個開關 |
| SWEPT ALONG THE CURVE | Other modeling methods、Sweep objects | 比較鐵軌的等距取樣和自適應取樣，再看隧道和鯨骨。 | `Adaptive rails`、`Show rail samples` |
| ONE RULE, MANY SHAPES | Parametric Instancing | 六座燈塔、六棵棕櫚樹和六顆岩石。同一列由同一個函式產生，上方是各自的參數。 | |
| AN ISLAND FROM NUMBERS | Parametric Instancing、Other modeling methods | 一組參數產生一座島，L-system 長出棕櫚樹。 | |
| SUBDIVISION STEP BY STEP | Subdivision | 並排比較四個細分等級，再加上網格線。 | `Compare levels 0 to 3`、`Wireframe` |
| FLOCK AND PARTICLES | Animation Techniques | 36 隻海鷗成群飛行；蒸汽、水花和火焰是粒子。 | |
| FROM DUSK TO STORM | Something cool | 黃昏的燈塔光束，接著是暴風雨和閃電。 | `Dusk`、`Storm`、`Strike now` |
| DEFEND THE TRAIN | Make it a game | 電腦自動遊玩第二幕。 | |
| ARMS THAT REACH | Animation Techniques | 海龍的觸手用反向運動學打向鐵軌。 | |
| THE TRACK BREAKS | Something cool | 大浪打斷軌道，玩家把控制點拖回來。 | |
| THANK YOU FOR RIDING | Artistic Points | 結尾。 | |

短版（`--cut short`）有 23 站，大約 166 秒，適合錄影。它包含同樣的 14 個評分項目，但是每一站比較短，順序也不同。短版另外有一站 YOUR SCORE AND YOUR RANK，展示海龍被打倒之後的結算畫面和等級。

## 4. 編輯模式

![編輯模式：左邊是面板，紅色球是控制點](images/editor.jpg)

### 滑鼠和鍵盤

| 操作 | 作用 |
| --- | --- |
| 1 | 切換到環繞視角（World）。 |
| 2 | 切換到俯視視角（Top）。這是正投影，適合排列控制點。 |
| 3 | 切換到車上視角（Train），並把視線轉回正前方。 |
| K | 畫一條新的軌道。再按一次停止。 |
| C | 在火車上貼貼紙。再按一次結束。 |
| 左鍵點選紅色球 | 選取控制點，選取後會變成黃色。再點一次重疊的位置，會選取下面的另一個控制點。 |
| 左鍵拖曳控制點 | 在水平面上移動控制點。 |
| Ctrl＋左鍵拖曳控制點 | 改變控制點的高度。在俯視視角裡，滑鼠往上移會升高控制點。 |
| N、Insert | 在選取的控制點之後加一個控制點。沒有選取時加在最後。 |
| Delete | 刪除選取的控制點。 |
| Ctrl+Z | 復原。拖曳一次算一個步驟。 |
| Ctrl+Y、Ctrl+Shift+Z | 重做。 |
| F | 在俯視視角顯示整條軌道。在環繞視角把鏡頭轉向選取的控制點；沒有選取時，回到預設角度。 |
| 左鍵點選海面 | 丟下一顆石頭，激起水花和漣漪。 |
| 右鍵拖曳 | 在環繞視角旋轉鏡頭；在車上視角轉頭；在俯視視角平移畫面。 |
| 中鍵拖曳 | 在環繞視角和俯視視角平移畫面。 |
| 滾輪 | 在環繞視角和俯視視角縮放。俯視視角以滑鼠的位置為中心。 |
| 空白鍵 | 讓火車開動或停止。 |
| 左 Shift（按住） | 衝刺。火車必須正在行駛。 |
| F1 | 顯示或隱藏面板。 |
| Tab，或點選右上角的 `PLAY (Tab)` | 回到標題畫面。 |

俯視視角把軌道畫成米白色的線，橘色箭頭表示行駛方向，控制點是有編號的圓盤。B-spline 不通過控制點，所以有一條細線把控制點連到它影響的位置。

![俯視視角：橘色箭頭是行駛方向，紅色圓盤是控制點](images/top-view.jpg)

車上視角不能選取控制點，也不會顯示控制點。滑鼠停在面板上時，拖曳和滾輪只會影響面板。

### 用滑鼠畫軌道

1. 按 **K**，或按面板的 `Draw a track (K)`。視角會切換成俯視，畫面上方出現 `DRAW A LOOP`。
2. 按住左鍵，在海上畫一個大圈。線不需要精準，也可以交叉。
3. 放開左鍵。手繪的線會先變平滑，接著出現控制點，最後變成鐵軌。
4. 程式會自動把首尾接起來、把太急的彎放寬、讓交叉的地方一上一下，並加上小山。軌道遇到高的島時會穿過隧道。
5. 按 1 或 3，就可以看火車在上面行駛。按 Ctrl+Z 可以回到原來的軌道。

畫到一半想取消時，按 Esc 或滑鼠右鍵。線太短或太亂時，程式會顯示原因，原來的軌道不會改變。

![畫軌道：左邊是手繪的線，右邊是程式算出的軌道](images/sketch.jpg)

### 在火車上貼貼紙

1. 按 **C**，或按面板的 `Decorate the train (C)`。火車會停下來，鏡頭移到火車頭旁邊。
2. 把面板上的貼紙拖到火車上，再放開左鍵。只點一下貼紙，會貼在鏡頭正對的車廂。
3. 按住車上的貼紙拖曳，它會沿著車廂的表面移動，也可以拖到另一節車廂。
4. 按 `<`、`>` 換車廂，按 `Other side` 看另一側。右鍵拖曳旋轉鏡頭。
5. 按 C、Esc 或 `Done (C)` 結束。貼紙會自動儲存，下次啟動和玩遊戲時都還在。

| 操作 | 作用 |
| --- | --- |
| 滾輪（滑鼠在選取的貼紙上），或 `Size` | 改變大小。滑鼠在其他地方時，滾輪是縮放鏡頭。 |
| Q、E | 向左、向右旋轉。 |
| Delete、Backspace | 刪除選取的貼紙。 |
| Ctrl+Z、Ctrl+Y | 復原、重做（macOS 使用 Cmd）。 |

想用自己的圖片時，把 PNG 或 JPG 檔案拖進視窗。程式會把它複製到執行檔旁邊的 `my_stickers` 資料夾。PNG 的透明部分不會顯示。貼紙的位置存在執行檔旁邊的 `seatrain_stickers.txt`。

截圖和錄影預設沒有貼紙，加上 `--stickers seatrain_stickers.txt` 才會顯示。

![左邊是貼紙面板，右邊是貼在火車頭和車廂上的貼紙](images/stickers.jpg)

## 5. 遊戲模式

### 操作

| 操作 | 作用 |
| --- | --- |
| 移動滑鼠 | 瞄準。機槍會轉向準星。 |
| 左鍵（按住） | 用機槍連續射擊，每秒 12 發，沒有彈藥限制。 |
| W、S | 加速、減速。 |
| Shift（按住） | 衝刺。衝刺會消耗能量，放開後能量會慢慢恢復。 |
| 空白鍵、Esc | 暫停或繼續。暫停選單有 `RESUME`、`RESTART`、`SETTINGS`、`TITLE`、`EDIT TRACK`。 |
| 1、2、3 | 切換環繞視角、追蹤視角（預設）和車上視角。 |
| R | 在暫停選單或結算畫面重新開始。 |
| Esc（結算畫面） | 回到標題畫面。 |
| Tab | 暫停。再按一次就會離開遊戲，回到編輯模式。 |
| 左鍵拖曳發亮的控制點 | 在海龍戰裡修復斷掉的軌道。按住 Ctrl 可以改變高度。 |

追蹤視角的鏡頭跟在機槍後方，會跟著準星轉動。滑鼠沒有往其他方向移動時，鏡頭會慢慢轉向海龍、弱點或需要修復的地方。重要的東西不在畫面裡時，畫面邊緣會出現箭頭。

### 一局的流程

1. **TREASURE HUNT（傍晚）。** 射擊漂在海上的 10 個寶箱，或讓火車直接撞上軌道上的寶箱。撞到的寶箱會補充 5 % 的血量和 30 % 的衝刺能量。這一幕最多 34 秒。
2. **MONSTER ATTACK（黃昏）。** 總共有 8 隻海怪和 12 條飛魚，分批出現。海怪對火車噴墨汁，飛行中的墨汁也可以射掉。飛魚先在火車旁邊跳兩排，再撲向車廂，每條只需要一發子彈。
3. **THE SEA DRAGON（暴風雨）。** 海龍戰，最多 130 秒。時間到了，海龍就會離開。

火車的血量歸零就輸了。打倒海龍就贏了。

### 海龍

海龍的血量每少三分之一，就會多一種攻擊。攻擊之後牠會累，眼睛發亮，張開的嘴裡也有一團火光，這些都是牠的弱點。畫面會用 WEAK SPOT 標出嘴巴的位置。射中發亮的地方，傷害是射擊身體的 5 倍。

| 攻擊 | 從哪個階段開始 | 怎麼應付 |
| --- | --- | --- |
| 大浪 | 1 | 觸手先打在鐵軌上，接著大浪會打斷軌道。請把發亮的控制點拖回原位（`DRAG THE GLOWING POINT`）。火車掉進缺口會扣 20 % 的血量。 |
| 墨汁炸彈 | 2 | 海龍抓住鐵軌，一次吐出 6 顆。紅圈表示炸彈會落在哪裡。可以煞車、衝刺或把它們射掉。一顆命中扣 10 % 的血量。 |
| 漩渦 | 3 | 漩渦會拉住火車。射破中間的心臟，或衝刺離開。 |

表中扣除的血量是 `NORMAL` 難度的數值。

![墨汁炸彈：紅圈表示落點](images/bombs.jpg)

![大浪打斷軌道，把發亮的控制點拖回原位就能修復](images/broken-track.jpg)

### 獎勵

遊戲中會漂來三種道具，射擊就能取得。道具會停留 14 秒，最後 3.5 秒開始閃爍。

| 道具 | 作用 |
| --- | --- |
| `REPAIR KIT!` | 恢復 25 % 的血量。火車受損越嚴重，越容易出現。 |
| `SPREAD SHOT!` | 8 秒內，每次射出 3 發子彈。 |
| `DOUBLE SCORE!` | 10 秒內，所有得分加倍。 |

![第二幕的飛魚群。DOUBLE SCORE 生效時，得分顯示成粉紅色](images/double-score.jpg)

### 計分

連續命中會累積連擊。每 15 次命中，倍率增加 1，最多 5 倍。6 秒沒有命中，或火車受傷，連擊就會歸零。

| 事件 | 基本分數 |
| --- | --- |
| 射中寶箱／撞上軌道上的寶箱 | 100／50 |
| 命中海怪／打倒海怪 | 12／300 |
| 射掉墨汁 | 75 |
| 射中飛魚／射中整群 6 條 | 75／另加 500 |
| 取得道具 | 100 |
| 射中海龍的身體／弱點 | 5／20 |
| 命中炸彈／射破炸彈 | 10／100 |
| 命中漩渦的心臟／射破心臟 | 10／500 |
| 修復軌道 | 400 |
| 打倒海龍 | 1500 |
| 結算（沒有輸的時候） | 剩下的血量 × 1500 ＋ 命中率 × 1500 |

結算畫面有三條長條：分數、命中率和火車剩下的血量。三項都達到標準才能得到該等級。畫面會寫出離下一個等級還差什麼。海龍被打倒以後開的槍不計入命中率。

| 等級 | 分數（目標的比例） | 命中率 | 剩下的血量 | 其他條件 |
| --- | --- | --- | --- | --- |
| S | 100 % | 70 % | 80 % | 打倒海龍 |
| A | 60 % | 50 % | 50 % | 打倒海龍 |
| B | 30 % | 30 % | 25 % | 時間到也可以 |
| C | 10 % | 15 % | 0 % | |
| D | 其他情況 | | | |

![結算畫面：三條長條和等級](images/results.jpg)

### 難度

| 項目 | Easy | Normal | Hard |
| --- | --- | --- | --- |
| 打倒一隻海怪需要的子彈數 | 8 | 12 | 15 |
| 墨汁的速度 | 80 % | 100 % | 115 % |
| 海怪兩次攻擊的間隔 | 150 % | 100 % | 80 % |
| 火車能承受的傷害 | 160 % | 100 % | 80 % |
| 海龍的血量 | 75 % | 100 % | 125 % |
| 目標分數（等級 S） | 45000 | 55000 | 60000 |

### 提示和注意事項

- 第一次玩的時候，畫面會在需要時顯示提示，例如 `AIM AND HOLD TO FIRE` 或 `SHOOT WHILE ITS EYES GLOW`。做到之後提示就會消失。設定頁可以重新開啟提示。
- 建議使用滑鼠玩遊戲。很多筆記型電腦在按著鍵盤時，觸控板會暫時沒有反應。
- 車頂會擋住槍管，所以機槍無法瞄準太低的位置。準星對準這種目標時，會顯示 `TOO LOW FOR THE GUN`。
- 自己的車廂和煙擋住準星時，會變成網點，露出後面的目標。
- 遊戲進行時，滑鼠游標會限制在視窗裡。切換到其他視窗時，遊戲會自動暫停，游標也會恢復正常。
- 在 Windows 上不需要先切換成英文輸入。程式的視窗不使用注音等輸入法，所有按鍵都會直接傳給遊戲。
- 連按五次 Shift 時，Windows 原本會詢問是否開啟「相黏鍵」。程式的視窗在最前面時，會暫時關閉這個快速鍵，以及「篩選鍵」的快速鍵（按住右邊的 Shift 8 秒）。切換到其他視窗或結束程式之後就會恢復。如果已經開啟相黏鍵或篩選鍵，程式不會更改它。
- 遊戲至少會使用 2 節車廂，因為機槍裝在最後的守車上。遊戲中也會關閉重力模式。離開遊戲之後，軌道、火車和天氣都會恢復成原來的樣子。
- 聲音全部由程式合成，所以沒有音效檔。電腦沒有音訊裝置時，程式仍然可以正常執行。

## 6. 面板說明

面板的標題是「Sea Train editor」，文字是英文。點選區段標題可以展開或收合。最上方的 `World (1)`、`Top (2)`、`Train (3)` 對應按鍵 1、2、3；`Guided tour` 會開始導覽。滑鼠停在大部分的項目上會顯示說明。

### Train（火車）

| 項目 | 作用 |
| --- | --- |
| `Decorate the train (C)` | 在火車上貼貼紙。 |
| `Run (Space)` | 讓火車開動或停止。 |
| `<<`、`>>` | 手動把火車往後或往前移動。按住按鈕會連續移動。 |
| `Speed` | 調整車速，範圍是 0 到 60。在重力模式裡，這是鏈條拉車上坡的速度。 |
| `Arc length` | 開啟時用弧長移動，速度固定。關閉時用曲線參數移動，速度會忽快忽慢。 |
| `Gravity` | 開啟重力模式：下坡加速、上坡減速。這個模式一律使用弧長。 |
| `Cars` | 調整車廂數，範圍是 1 到 8，包含火車頭。兩節以上時，最後一節是守車。 |
| `Headlight` | 開關車頭燈。 |
| `Current speed` | 顯示火車目前的實際速度。 |

### Track（軌道）

| 項目 | 作用 |
| --- | --- |
| `Undo`、`Redo` | 復原和重做。移動、加點、刪點、旋轉、載入、重設、畫軌道、插入迴圈和切換曲線都可以復原。 |
| `Frame (F)` | 和 F 鍵相同。 |
| `Curve` | 選擇曲線：`Linear`（折線）、`Cardinal`（通過控制點，$C^1$）、`Cubic B-spline`（預設，$C^2$）、`Interpolating`（通過控制點，$C^2$）。 |
| `Add point (N)` | 在選取的控制點和下一點之間加一個控制點。沒有選取時加在最後一點之後。 |
| `Delete point (Del)` | 刪除選取的控制點。軌道至少要保留 4 點。 |
| `Insert loop` | 在選取的控制點和下一點之間插入一個垂直迴圈。軌道太陡時不會插入，並顯示原因。 |
| `Point` | 顯示選取的控制點編號，也可以直接輸入。編號從 1 開始，0 表示沒有選取。 |
| `R+X`、`R-X`、`R+Z`、`R-Z` | 把選取的控制點的「上方向」繞 X 軸或 Z 軸旋轉 15 度，用來做傾斜或倒轉的軌道。球上的短棒表示上方向。 |
| `Position` | 顯示選取的控制點的座標。可以左右拖曳數字，也可以按住 Ctrl 點選後直接輸入。 |
| `Draw a track (K)` | 用滑鼠畫一條新的軌道。 |
| `Show points` | 顯示或隱藏控制點。 |
| `Adaptive rails` | 開啟時，鐵軌在彎曲處取樣較密、平直處較疏。關閉時，鐵軌每隔 1 單位取樣一次。 |
| `Show rail samples` | 在鐵軌上用黃點標出每一個取樣位置。 |
| `Compare with even spacing` | 用同樣數量的點，和等距取樣比較。前兩個開關都開啟時才能使用。 |
| `Samples` | 比較時只使用一部分的取樣點，差別會更明顯。 |
| `Look at the largest gap` | 比較時，把鏡頭移到等距取樣誤差最大的地方。 |
| `Length`、`rail samples` | 顯示軌道總長和鐵軌的取樣數。開啟 `Show rail samples` 時，下方另外顯示鐵軌和曲線的最大距離。 |
| `File`、`Load` | 選擇軌道檔，再按 `Load` 載入。只選擇檔名並不會載入。 |
| `Reset` | 恢復成 4 個控制點的圓形軌道。 |
| `Name`、`Save` | 輸入檔名（英文和數字）後存檔。檔案存在 `assets/tracks`。同名的檔案已經存在時，要按 `Replace` 才會覆蓋。 |

軌道檔和課程範例程式使用同一種文字格式。第一行是控制點數，之後每行是一個控制點的 `x y z`，後面可以再接上方向的 `x y z`。

### Sky and weather（天空和天氣）

| 項目 | 作用 |
| --- | --- |
| `Sunset`、`Dusk`、`Storm` | 切換傍晚、黃昏和暴風雨。天空、海面和光線會在 5 秒內慢慢改變。 |
| `Moving clouds` | 雲會慢慢移動。 |
| `Wind` | 棕櫚樹和旗子隨風擺動。 |
| `Lighthouse beams` | 開關燈塔旋轉的光束。 |
| `Boats and buoys` | 顯示或隱藏帆船和浮標。 |
| `Rain` | 暴風雨時下雨。 |
| `Lightning` | 開關閃電。這個設定會儲存。 |
| `Strike now` | 立刻打一次閃電。只有暴風雨時可以使用。 |

### Water（水面）

| 項目 | 作用 |
| --- | --- |
| `Sine waves`、`Amplitude` | 開關正弦波形成的大浪，並調整總振幅。 |
| `Height map`、`Strength` | 開關高度圖動畫形成的細波，並調整強度。 |
| `Wave equation`、`Persistence` | 開關波動方程式算出的漣漪，並調整保留率。數值越接近 1，漣漪持續越久。 |
| `Scene reflection` | 開啟時，水面反射場景。關閉時，只反射天空的 cubemap。 |
| `Scene refraction` | 開啟時，可以透過水面看到水下的場景。關閉時，只折射天空的 cubemap。 |
| `Caustics` | 開關淺水底的亮線網紋。 |
| `Refractive index` | 調整折射率，範圍是 1 到 2。水的折射率大約是 1.33。 |

### Rendering（畫面）

| 項目 | 作用 |
| --- | --- |
| `Style` | 畫風：`Comic`（漫畫）、`Realistic`（寫實）、`Coloured pencil`（色鉛筆）、`Woodblock print`（浮世繪版畫）。和設定頁的 `STYLE` 相同，會儲存。 |
| `Quality` | 畫質：`Low`、`Medium`、`High`。見[第 10 節](#10-畫質和效能)。 |
| `Dynamic resolution` | 顯示卡來不及時降低解析度。旁邊顯示目前實際畫的大小。 |
| `Flat bands` | 開啟時，光影是兩階的平塗顏色。關閉時是連續的光影。只用在漫畫風。 |
| `Halftone dots` | 開關陰影裡的漫畫網點。只用在漫畫風。 |
| `Ink outline`、`Line width` | 開關漫畫描邊，並調整線條寬度（1 到 5）。數值是視窗高度 720 時的像素數，其他高度會等比例縮放。只用在漫畫和浮世繪。 |
| `Anti-aliasing` | 開關 FXAA 反鋸齒。 |
| `Dithering` | 加入看不見的雜訊，避免天空出現一條一條的色帶。 |
| `Bloom` | 開關亮部的光暈。 |
| `Shadows` | 開關太陽和車頭燈的陰影。 |
| `Parallax rock` | 開關隧道岩壁的視差效果。 |
| `Rock normal map` | 開關岩石和隧道岩壁的法線貼圖。 |
| `Dash effect` | 選擇衝刺效果：`Speed lines`（速度線，預設）、`Radial blur`（放射模糊）、`Chromatic warp`（色散扭曲）。寫實風格用放射模糊代替速度線；色鉛筆和浮世繪一律用速度線。 |

### Sound and controls（聲音和控制）

`Volume`、`Music`、`Effects`、`Mouse speed`、`Full screen (F11)`、`Hints` 和設定頁的項目相同，而且會儲存。

### Showcase（展示）

在海面上的石座展示遊戲裡的生物和道具，不必進入遊戲。

| 項目 | 作用 |
| --- | --- |
| `Show a creature of the game` | 顯示生物，並把鏡頭移過去。 |
| `Creature` | 選擇 `Sea monster`（海怪）、`Boss head`（海龍的頭）、`Flying fish`（飛魚）或 `Bonuses`（三種道具）。 |
| `Compare levels 0 to 3` | 並排顯示四個細分等級，並標示三角形數。只有海怪和海龍可以使用。 |
| `Wireframe` | 在表面上加畫網格線。 |
| `Subdivision` | 調整 Loop subdivision 的次數，也會影響遊戲裡的生物。 |
| `Dissolve` | 用滑桿控制像素碎裂的程度。 |
| `Shatter` | 播放一次碎裂動畫，之後生物會恢復。 |
| `Look at it` | 把鏡頭移回展示的生物。 |
| `Spit ink bombs` | 示範海龍的墨汁炸彈。 |
| `Open a whirlpool` | 在海上打開一個漩渦，幾秒後會自己關閉。 |

![三種道具和它們的三角形數](images/bonuses.jpg)

### Performance（效能）

| 項目 | 作用 |
| --- | --- |
| `All on`、`All off` | 一次開啟或關閉所有技巧。 |
| 9 個開關 | 分別開關 `Instancing`、`Frustum culling`、`Level of detail`、`Adaptive rails`、`Cached static shadows`、`Skip deep water`、`Water tile culling`、`Half-size reflection`、`Caustics at 30 Hz`。 |
| `Frame`、`CPU`、`GPU` | 顯示兩張畫面的間隔、CPU 的時間和 GPU 的時間。 |
| 長條圖 | 顯示每個 pass 的 GPU 時間。顯示卡不支援計時時不會出現。 |

面板最下方顯示每秒畫面數、draw call 數、剔除的物件數、三角形數和粒子數。這裡的數字包含所有的 pass 和水面。

## 7. 附贈的軌道

`assets/tracks` 裡有下列我們自己製作的軌道。其他檔案（`figure8.txt`、`loop0.txt`、`reset.txt`、`spiral.txt`、`sqiggle.txt`）來自課程。

| 檔案 | 用途 |
| --- | --- |
| `archipelago.txt` | 啟動時的軌道，繞行群島，並穿過一座山。 |
| `three_tunnels.txt` | 依序穿過三座島的隧道，適合看鯨骨拱門和岩壁。 |
| `sea_loop.txt` | 一個垂直迴圈。火車在頂點上下顛倒，座標框架不會翻轉。 |
| `corkscrew.txt` | 連續兩圈的螺旋。火車一邊前進，一邊繞著軸心旋轉。 |
| `big_drop.txt` | 高度從 60 降到 6 的大落差，後面接著越來越低的小山，適合重力模式。 |
| `uneven_flat.txt` | 完全水平、控制點間距很不平均的軌道，適合比較弧長參數化。 |

## 8. 各項功能的示範步驟

導覽會自動展示大部分的功能。下面的步驟可以自己動手確認。

### 基本軌道系統

1. **介面和視角。** 依序按 1、2、3。畫面會切換成環繞、俯視和車上視角。
2. **編輯控制點。** 按 2，拖曳一個紅色球，軌道會立刻跟著改變。按 N 加一點，再按 Delete 刪除它。按 Ctrl+Z 可以逐步復原。
3. **改變高度。** 按 1，按住 Ctrl 拖曳控制點。軌道會升高或降低，支架也會跟著伸長或縮短。
4. **存檔和讀檔。** 在 `Name` 輸入檔名並按 `Save`。接著按 `Reset`，再從 `File` 選擇剛才的檔案並按 `Load`。軌道會恢復。用同一個檔名再存一次，程式會先詢問是否覆蓋。
5. **曲線種類。** 把 `Curve` 依序切換成四種。`Linear` 有明顯的轉角，`Cardinal` 會通過每個控制點，`Cubic B-spline` 最平滑但不一定通過控制點，`Interpolating` 同時平滑並通過控制點。
6. **火車和速度。** 按空白鍵開動火車，拖曳 `Speed`，並觀察 `Current speed`。停車後按 `<<` 和 `>>` 手動移動。

### 弧長參數化

1. 載入 `uneven_flat.txt`，按 2 切換到俯視視角，再按空白鍵。
2. 保持 `Arc length` 開啟。`Current speed` 固定不變。
3. 關閉 `Arc length`。火車在控制點密集的彎道變得很慢，在控制點稀疏的直線變得很快。
4. 重新開啟 `Arc length`，速度又會固定。

枕木永遠依照弧長等距排列，不受這個開關影響。

### 迴圈、螺旋和座標框架

1. 載入 `sea_loop.txt`，按 3 切換到車上視角，再按空白鍵。通過迴圈頂點時，世界會上下顛倒，但畫面不會突然翻轉。
2. 載入 `corkscrew.txt`，重複相同的步驟。
3. 按 1 從外面觀察。鐵軌、枕木和車廂的上方向會連續旋轉。
4. 重新載入 `archipelago.txt`，按 1，在 `Point` 輸入 4，按 `Insert loop`。軌道會多出一個垂直迴圈，火車可以直接通過。

![通過 sea_loop.txt 的垂直迴圈](images/loop.jpg)

### 重力模式

1. 載入 `big_drop.txt`，開啟 `Gravity`，再按空白鍵。
2. 觀察 `Current speed`。上坡時，鏈條以接近固定的速度拉車；越過頂點後，速度明顯增加。
3. 按 3 從車上體驗第一個大落差。中間車廂的乘客會在下坡時從前排往後排舉起雙手，按 1 可以從外面看到。

### 多節車廂和轉向架

1. 載入 `uneven_flat.txt`，把 `Cars` 調到 8。
2. 按 1，把鏡頭拉近到彎道。每節車廂前後的轉向架都貼著軌道，並各自轉向；車廂之間保持固定距離。
3. 把 `Speed` 調到 5，把鏡頭拉近火車頭的側面。車輪依行駛距離轉動，連桿和活塞跟著動輪運作。停車後按住 `<<`，它們會反向運作。

### 自適應取樣

1. 載入 `big_drop.txt`，開啟 `Show rail samples`。黃點是取樣位置，在彎曲處較密，在平直處較疏。
2. 關閉 `Adaptive rails`。取樣數從 224 增加到 578，但鐵軌的外觀幾乎相同。再重新開啟它。
3. 載入 `sqiggle.txt`，按 2，再開啟 `Compare with even spacing`。青色的鐵軌使用同樣數量的點，但是間距相等。面板和標籤會寫出兩者和曲線的最大距離：35 個點時，自適應是 0.58，等距是 2.88。

![同樣是 35 個點：黃點是自適應取樣，青色是等距取樣](images/compare.jpg)

### 隧道、支架和車頭燈

1. 載入 `three_tunnels.txt`，再按空白鍵。軌道穿過三座島，每個洞口都有一排鯨魚的肋骨。
2. 按 3 進入車上視角。在隧道裡切換 `Parallax rock`。開啟時，石塊會凸出來，並互相遮擋和投下陰影；關閉時，岩壁變平。再關閉 `Rock normal map`，岩壁就只剩下平面的圖案。
3. 在隧道裡切換 `Headlight`。燈光會在牆上投影出火車頭的圖案，而且不會穿過岩壁。
4. 載入 `archipelago.txt`，按 1，拖動山附近的控制點。山、路塹、隧道、肋骨和樹木會跟著更新。
5. 載入 `spiral.txt`。支架會避開下面的軌道，也不會擋住火車。

![隧道裡的車上視角](images/ride.jpg)

### 三種水波

1. 展開 `Water`，關閉 `Height map` 和 `Wave equation`，只留下 `Sine waves`。海面只剩一條一條的長浪，浪峰有泡沫。調整 `Amplitude` 可以改變浪高。
2. 只開啟 `Height map`。海面只剩下細碎的波紋。
3. 只開啟 `Wave equation`，再點選海面。漣漪會往外擴散，並和其他漣漪疊加。降低 `Persistence`，漣漪會更快消失。

![由左到右：只有正弦波、加上高度圖、再加上波動方程式的漣漪](images/waves.jpg)

### 反射、折射和焦散

1. 把鏡頭降低到海面附近，切換 `Scene reflection`。開啟時，水面反射島嶼、軌道和火車；關閉時，只反射天空。
2. 把鏡頭移到島嶼的淺水處，切換 `Scene refraction`。開啟時，可以看到水下的沙灘和礁石；關閉時，只折射天空。
3. 在淺水處切換 `Caustics`。開啟時，沙地、水下的岩石和支架上會出現移動的亮線網紋。點選附近的海面，漣漪會在水底形成一圈亮紋。
4. 調整 `Refractive index`，水下景物的偏移量會改變。

![由左到右：關閉折射、開啟折射、再開啟焦散](images/caustics.jpg)

### 天氣

1. 展開 `Sky and weather`，按 `Storm`。5 秒內，天空變暗，浪變大，開始下雨。軌道和隧道下方不會淋到雨。
2. 按 `Strike now`。閃電先出現，幾秒後才聽到雷聲，距離越遠越晚。
3. 按 `Dusk`，觀察燈塔的光束掃過島嶼和海面。
4. 切換 `Wind`，棕櫚樹和旗子會停止擺動。

### 漫畫風格

1. 展開 `Rendering`，依序切換 `Flat bands`、`Halftone dots` 和 `Ink outline`，並調整 `Line width`。
2. 按 3，再按住左 Shift 衝刺。畫面四周會出現速度線。用 `Dash effect` 比較另外兩種效果。
3. 看火車頭的煙囪。蒸汽是輪廓清楚的卡通煙團，會變大、上升並消失。

### 四種畫風

1. 展開 `Rendering`，依序選擇 `Style` 的四個選項。海水、天空、火車和陸地都會一起改變。
2. 按 Tab 開始遊戲，在設定頁用 `STYLE` 切換，海龍和暴風雨也有各自的畫法。

導覽一律使用漫畫風，結束後會回到你選的畫風。

![左上：漫畫。右上：寫實。左下：色鉛筆。右下：浮世繪](images/styles.jpg)

### 細分曲面和像素碎裂

1. 展開 `Showcase`，勾選 `Show a creature of the game` 和 `Compare levels 0 to 3`。四隻海怪並排顯示，從有稜角變成平滑。
2. 勾選 `Wireframe`，可以看到每一級的網格。
3. 關閉 `Compare levels 0 to 3`，按 `Shatter`。海怪會碎成方塊再消失。

![四個細分等級和網格線](images/levels.jpg)

### 海鷗

1. 啟動程式就會看到海鷗繞著主島飛。牠們會避開島嶼、燈塔和火車。
2. 點選海鷗下方的海面。牠們會往四周散開，幾秒後重新聚集。

### 墨汁、觸手和漩渦

1. 展開 `Showcase`，按 `Spit ink bombs`。墨汁是會晃動的液體，兩團靠近時會融合。
2. 按 `Open a whirlpool`，觀察海面凹下去和旋轉的泡沫。
3. 開始遊戲，進行到海龍戰。前方的觸手會舉起，打在火車附近的鐵軌上。吐炸彈時，觸手會抓住鐵軌。

### 效能技巧

1. 展開 `Performance`，按 `All off`，觀察面板最下方的 draw call 數和三角形數。
2. 按 `All on`。draw call 會大幅減少，畫面幾乎不變。
3. 逐一切換每個項目，看長條圖裡哪一個 pass 變長。

## 9. 截圖和錄影

錄影功能以固定的時間間隔產生每一張畫面，所以在慢的電腦上，影片也不會掉格。

| 參數 | 作用 |
| --- | --- |
| `--screenshot 檔名.png` | 模擬一段時間後存成圖片並結束程式。和 `--play` 一起使用時，由電腦自動遊玩。 |
| `--time 秒數` | 截圖前要模擬的秒數，預設是 2 秒。 |
| `--tour-shot 站 秒數 檔名.png` | 儲存導覽的某一站、某一秒的畫面。預設大小是 1920×1080。 |
| `--record 資料夾` | 把每一張畫面和聲音存進資料夾。和 `--tour`、`--play`、`--title` 或 `--edit` 一起使用。預設大小是 1920×1080。 |
| `--fps 60`、`--fps 30` | 每秒的畫面數，預設是 60。 |
| `--seconds 秒數` | 錄影長度。導覽預設錄完全部，其他模式預設是 60 秒。 |
| `--mp4 檔名.mp4` | 錄完後呼叫 ffmpeg 做成影片。電腦必須先安裝 ffmpeg。 |
| `--continue` | 保留已經完成的畫面，從中斷的地方繼續。 |
| `--frames 第一張 最後一張` | 只產生這一段畫面，讓幾個程式同時分工。負責第 0 張的程式也會儲存聲音。 |
| `--sound-only` | 只產生聲音 `sound.wav`。 |
| `--png` | 把畫面存成 PNG，不使用 JPG。 |

例子：

```
SeaTrain --edit --track sea_loop.txt --view train --time 5 --screenshot ride.png
SeaTrain --tour-shot 2 7.6 splines.png
SeaTrain --tour --cut short --record movie --mp4 tour.mp4
SeaTrain --play --seconds 90 --record round --mp4 round.mp4
```

錄影時按 Ctrl+C 可以中斷，再用同樣的命令加上 `--continue` 繼續。沒有使用 `--mp4` 時，程式結束前會顯示可以直接執行的 ffmpeg 命令。影片的寬和高必須是偶數。

## 10. 畫質和效能

### 三種畫質

| 項目 | Low | Medium | High |
| --- | --- | --- | --- |
| 畫面最多 | 1280×720 | 1920×1080 | 和視窗相同 |
| 陰影貼圖 | 1024 | 2048 | 2048 |
| 水下的畫面 | 一半大小 | 一半大小 | 完整大小 |
| 海面網格 | 224 × 224 | 352 × 352 | 352 × 352 |

畫面會放大到視窗的大小，文字和選單永遠是完整的解析度。畫面太慢時，請先把 `Quality` 調低，再開啟 `Dynamic resolution`。

### 量測

`SeaTrain --benchmark` 會用固定的鏡頭路徑量測每一項效能技巧和三種畫質，把表格印在終端機，並寫入目前資料夾的 `benchmark.txt`。

在 Windows 上也可以連按兩下 `SeaTrain.exe` 旁邊的 `benchmark.bat`。量測完成後會自動打開報告。量測時請讓程式的視窗留在最前面。

| 參數 | 作用 |
| --- | --- |
| `--benchmark 檔案` | 寫入指定的檔案。 |
| `--benchmark --frames 數量` | 每一輪量測的 frame 數。沒有指定時由程式自動決定，全部大約需要 90 秒。 |

報告的最後一行會寫出這台電腦適合的畫質。

## 11. 程式寫入的檔案

| 檔案 | 位置 | 內容 |
| --- | --- | --- |
| `seatrain_scores.txt` | 執行檔旁邊 | 每個難度的最高分。刪除它就會清除紀錄。 |
| `seatrain_settings.txt` | 執行檔旁邊 | 畫質、音量、滑鼠速度等設定。刪除它就會恢復預設值，並重新量測畫質。 |
| `seatrain_stickers.txt` | 執行檔旁邊 | 火車上的貼紙。刪除它就會清除全部的貼紙。 |
| `my_stickers` 資料夾 | 執行檔旁邊 | 拖進視窗的圖片。 |
| 軌道檔 | `assets/tracks` | 按 `Save` 時寫入。 |
| `benchmark.txt` | 目前的資料夾 | 量測報告。 |
| 截圖、錄影的畫面、`sound.wav` 和影片 | 參數指定的位置 | 使用截圖或錄影參數時寫入。 |

程式不會寫入其他檔案，也不會連上網路。

在 Windows 上，程式的視窗在最前面時，會暫時關閉「相黏鍵」和「篩選鍵」的快速鍵。如果程式被強制結束，快速鍵會在下次登入 Windows 時恢復。

## 12. 疑難排解

| 問題 | 處理方式 |
| --- | --- |
| Windows 11 的「智慧型應用程式控制」封鎖程式 | 這項功能會封鎖所有沒有數位簽章的程式，而且不能只放行其中一個。請換一台電腦執行。 |
| 出現 `This computer cannot open a window with OpenGL 4.1.` | 顯示卡或驅動程式不支援 OpenGL 4.1。請更新驅動程式，並避免透過遠端桌面執行。 |
| 出現 `The folder "assets" is missing.` | 請把 `assets` 資料夾放在執行檔旁邊。 |
| 出現 `cannot load the images in textures/waves` | `assets/textures/waves` 必須有 200 張 512×512 的圖片，檔名從 `000.png` 到 `199.png`。請重新複製整個 `assets`。 |
| 找不到面板 | 按 F1。標題畫面和遊戲模式不顯示編輯面板，請先按 Tab 進入編輯模式。 |
| 看不到控制點 | 請確認 `Show points` 已開啟，而且目前不是車上視角。 |
| 按空白鍵或數字鍵沒有反應 | 如果正在 `Name`、`Point` 或 `Position` 輸入文字，請先點選其他地方。 |
| 火車不動 | 請確認 `Run` 已開啟，而且 `Speed` 大於 0。 |
| 載入軌道失敗 | 面板會顯示原因和出錯的控制點。第一行必須是點數（至少 4），之後每行必須有 3 或 6 個數字。 |
| 最高分或設定沒有保留 | 請確認執行檔所在的資料夾可以寫入。 |
| 存檔失敗 | 請確認 `assets/tracks` 可以寫入。如果程式放在唯讀的位置，請複製到自己的資料夾。 |
| 畫面太慢 | 請使用 Release 組態，在設定頁把 `QUALITY` 調低，並開啟 `DYNAMIC RESOLUTION`。 |
| 閃電太刺眼 | 請在設定頁關閉 `LIGHTNING FLASHES`。 |
| 沒有聲音 | 請檢查系統的輸出裝置和設定頁的音量，再重新啟動程式。 |
| 編輯過的軌道在急彎處變形 | 請把控制點拉開，或在彎道增加控制點。彎道的半徑最好大於 12 單位。 |
