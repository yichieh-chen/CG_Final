# 海上列車技術文件

本文件說明「海上列車」的演算法、繪圖流程和評分項目的對應位置。操作方式請看[使用手冊](USER_MANUAL.md)。

程式使用 C++17、OpenGL 4.1 core 和 GLSL 410。沒有沿用課程的 template，也沒有載入任何外部的 3D 模型；所有模型都由程式產生。唯一的外部素材是課程提供的 200 張水波高度圖。第三方函式庫的版本記在 [third_party/README.md](../third_party/README.md)。

世界座標是右手系，+Y 向上。水面是 $y=0$，海底是 $y=-18$。

## 1. 程式結構

| 資料夾 | 內容 |
| --- | --- |
| `src/core` | 不依賴 OpenGL 的演算法：掃掠、細分、L-system、程式化模型、射線選取、視錐。 |
| `src/world` | 場景狀態：軌道、火車、鐵軌網格、島嶼的位置。 |
| `src/gfx` | OpenGL 物件的包裝：Shader、Texture、Mesh、Framebuffer。 |
| `src/render` | 各個繪圖 pass、水面、天空、粒子和後處理。 |
| `src/game` | 遊戲規則和 Boss 戰。 |
| `src/ui`、`src/app` | 編輯面板、視窗、主迴圈、鏡頭和音效。 |

`src/world` 不知道自己如何被繪製。`WorldRenderer` 每個 frame 把場景轉成一份繪圖清單（`RenderList`），陰影、反射、折射和主畫面都使用同一份清單。

模擬固定每秒執行 60 次。畫面太慢時會補跑模擬步驟，但每個 frame 最多補 0.1 秒，避免越補越慢。

## 2. 軌道曲線

程式位置：`src/world/Track.cpp`。

軌道是封閉曲線，有 $n$ 個控制點 $P_0,\dots,P_{n-1}$，至少 4 個。參數 $u\in[0,n)$，整數部分 $i$ 選出曲線段，小數部分是 $t$：

$$
C(u)=\begin{bmatrix}t^3&t^2&t&1\end{bmatrix} M \begin{bmatrix}P_{i-1}\\P_i\\P_{i+1}\\P_{i+2}\end{bmatrix}
$$

索引對 $n$ 取餘數，所以曲線一定封閉。三種曲線的矩陣如下。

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

程式直接計算每個矩陣乘開後的權重。切線使用權重對 $t$ 的導數。如果控制點重疊，使導數接近零，程式會改用附近兩點的連線方向。

我們自製的 `sea_loop.txt`、`corkscrew.txt` 和 `big_drop.txt` 先設計曲線要通過的點 $Q_i$，再解週期性的線性方程組 $\tfrac16(P_{i-1}+4P_i+P_{i+1})=Q_i$，求出 B-spline 的控制點。所以曲線會精確通過設計的位置。

## 3. 弧長參數化

程式位置：`Track::rebuild`、`Track::paramAt`、`Track::arcLengthAt`。

曲線長度是 $s(u)=\int_0^u\lVert C'(v)\rVert\,dv$，沒有簡單的解析解，所以使用數值方法：

1. 把每一段曲線分成 64 小格。每格用三點 Gauss 求積計算長度，再累加成表格。三點的位置是中點和中點 $\pm\sqrt{3/5}\,h$，權重是 $\tfrac89,\tfrac59,\tfrac59$，其中 $h$ 是半格的寬度。
2. 由弧長查參數時，先用二分搜尋找到所在的小格，再用線性內插取得初始值。
3. 接著執行 4 次 Newton 迭代：$u\leftarrow u-\dfrac{s(u)-s^*}{\lVert C'(u)\rVert}$。如果結果超出目前的區間，就改用區間中點，因此一定收斂。

開啟弧長參數化時，火車每步前進 $\Delta s=v\,\Delta t$。關閉時，火車每步前進 $\Delta u=v\,\Delta t\cdot n/L$，其中 $L$ 是軌道總長。兩種方式繞一圈的時間相同，但是關閉時速度和 $\lVert C'(u)\rVert$ 成正比。

以自製的 `uneven_flat.txt` 測試，`Speed` 設成 25。開啟弧長時，速度的變化小於 0.1；關閉時，最高速度超過最低速度的 5 倍。這項檢查寫在 `tests/test_assets.cpp`。

## 4. 座標框架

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

## 5. 火車、轉向架和乘客

程式位置：`src/world/Train.cpp`、`src/core/ModelsTrain.cpp`。

火車的位置用火車頭前轉向架的弧長記錄。每節車廂長 10，車廂之間相隔 1.5，前後轉向架相距 6。

車廂是剛體，所以兩個轉向架之間的**直線距離**必須固定。在彎道上，直線距離比弧長短。程式從前轉向架往後搜尋，再用二分法找到直線距離剛好等於 6 的位置。下一節車廂的前轉向架也用同樣的方法決定，直線距離是 5.5。因此車廂在急彎中仍然保持相連，車輪也都落在軌道上。

- 每個轉向架使用自己位置上的軌道框架，所以會獨立轉向。
- 車身的前方是後轉向架指向前轉向架的方向，車身的上方是兩個轉向架上方向的和。

車上視角的視線從後轉向架指向前方 10 單位的軌道，並使用車身的上方向，所以畫面穩定，在迴圈中也不會翻轉。

火車下坡時，乘客會舉起雙手。切線的 $y$ 分量小於 $-0.25$ 時開始舉手，大於 $-0.1$ 時才放下，避免在小起伏中反覆切換。動作由 5 個姿勢的模型依序切換。

## 6. 重力模式

程式位置：`Train::advanceByPhysics`。

重力模式使用能量守恆，加上滾動摩擦和空氣阻力。火車移動 $\Delta s$、平均高度改變 $\Delta h$ 時：

$$
v'^2=v^2-2\left(g\,\Delta h+(\mu g+k v^2)\,\Delta s\right)
$$

其中 $g=15$、$\mu=0.012$、$k=0.0015$。高度使用所有車廂的平均值，因此長火車越過山頂時，速度變化比較平緩。

上坡時，如果速度低於鏈條的速度，鏈條會用加速度 20 把火車拉到鏈條速度，也就是面板上的 `Speed`，但至少是 4。平地和下坡時，驅動輪只維持鏈條速度的一半。因此火車不會停在半路，而第一個大下坡仍然明顯加速。在 `big_drop.txt` 上，`Speed` 為 25 時，速度大約在 24 到 42 之間變化。

模擬步長不超過 1/120 秒。

## 7. 軌道網格和自適應取樣

程式位置：`src/world/TrackMesh.cpp`、`Track::sample`、`src/core/Sweep.cpp`。

### 掃掠

`sweep()` 把 2D 截面沿著一串框架移動。截面上的點 $(x,y)$ 在框架 $i$ 的位置是 $C_i+xR_i+yU_i$。截面的尖角會保留硬邊，圓滑的角會平均法線。開放的路徑兩端用 ear clipping 三角化封口，因此凹多邊形也可以使用。

掃掠用於鐵軌、枕木、支架的橫梁、隧道和隧道地板。

### 鐵軌、枕木和支架

- 鐵軌的截面是工字形。兩條鐵軌由中心線沿側向 $R$ 偏移，而不是在世界座標平移控制點，所以間距固定。
- `Linear` 軌道的轉角使用斜接（mitre joint），避免轉角處的軌距變窄。
- 枕木依弧長等距排列，間距約 3 單位，並用 instancing 繪製。
- 支架約每隔 18 單位一座，延伸到海底，由兩支斜柱、橫梁和交叉斜撐組成。軌道太陡或上下顛倒時不放支架。如果支架會穿過下方軌道的行車空間，也會省略。

### 自適應取樣

把曲線的每一小格換算成「成本」：

$$
c=\max\left(\frac{\Delta\theta}{\theta_{max}},\frac{\Delta s}{s_{max}}\right)
$$

$\Delta\theta$ 是切線轉角和上方向轉角中較大的一個。鐵軌使用 $\theta_{max}=0.05$ 弧度、$s_{max}=12$。把總成本等分之後，每個取樣間隔都同時符合兩個限制，而且彎曲處較密、平直處較疏。關閉自適應取樣時，每隔 1 單位取一個樣本。

| 軌道 | 長度 | 均勻取樣數 | 自適應取樣數 | 鐵軌三角形（均勻 → 自適應） |
| --- | --- | --- | --- | --- |
| `archipelago.txt` | 708 | 708 | 170 | 33,984 → 8,160 |
| `sea_loop.txt` | 640 | 641 | 272 | 30,768 → 13,056 |
| `corkscrew.txt` | 618 | 618 | 389 | 29,664 → 18,672 |
| `big_drop.txt` | 578 | 578 | 207 | 27,744 → 9,936 |
| `uneven_flat.txt` | 380 | 380 | 190 | 18,240 → 9,120 |

### 隧道

程式位置：`buildTunnel`、`WorldRenderer::rebuildTrack` 和 `src/render/WorldRenderer.cpp` 的 `buriedRanges`、`cutTunnel`。

1. 每隔約 2 單位檢查軌道是否低於島嶼的地面，找出被埋住的弧長區間。區間兩端各延長 6 單位。延長後不超過 24 單位的區間視為輕微接觸，不建造隧道。
2. 沿著區間掃掠一個馬蹄形截面，內側半寬是 8。隧道因此跟著軌道彎曲和傾斜。
3. 刪除落在隧道內部的地形三角形，讓洞口打開。判斷時檢查三角形的重心和三邊的中點。

編輯軌道之後，隧道和地形會重新計算。

## 8. 水面的三種波

程式位置：`src/render/Water.cpp`、`WaterSim.cpp`、`HeightMapSequence.cpp` 和 `assets/shaders/water_surface.glsl`。

三種波各自提供高度和斜率 $(h,\partial h/\partial x,\partial h/\partial z)$，水面是三者的和：

$$
h=h_{sine}+h_{map}+h_{wave},\qquad N=\frac{(-\partial h/\partial x,\;1,\;-\partial h/\partial z)}{\lVert\cdot\rVert}
$$

Vertex shader 用高度移動網格頂點，fragment shader 用斜率計算每個像素的法線。

### 正弦波

$$
h_{sine}=\sum_{i=1}^{6}A_i\sin(\mathbf{k}_i\cdot\mathbf{x}-\omega_i t),\qquad \lVert\mathbf{k}_i\rVert=\frac{2\pi}{\lambda_i},\quad \omega_i=\sqrt{9.81\,\lVert\mathbf{k}_i\rVert}
$$

波長從 12 到 64，方向各不相同。$\omega$ 使用深水波的色散關係，所以長波跑得比較快。斜率由解析微分得到。網格太粗，無法表現某個波長時，該波的振幅會淡出，避免鋸齒。

同一組公式也有 CPU 版本 `sineWaveHeight()`，可以讓漂浮的物件跟著海浪起伏，不需要從 GPU 讀回資料。

### 高度圖

200 張圖以每秒 30 張的速度循環播放。程式把圖片縮小成 256×256，存進 texture array。每個 frame 內插相鄰的兩張，再用 3×3 Sobel 計算斜率，並產生 mipmap。Sobel 也能平滑 8-bit 圖片的階梯。水面用兩種大小和方向疊加同一張結果，隱藏重複的圖樣。

### 波動方程式

$$
\frac{\partial^2h}{\partial t^2}=c^2\left(\frac{\partial^2h}{\partial x^2}+\frac{\partial^2h}{\partial z^2}\right)
$$

模擬範圍是原點周圍 ±200 單位，解析度為 512×512，波速 $c=14$。兩張 RG32F 貼圖輪流當來源和目標，分別儲存目前和上一步的高度。更新公式是：

$$
h^{n+1}=h^n+d\,(h^n-h^{n-1})+C^2\,\nabla^2h^n,\qquad C=\frac{c\,\Delta t}{\Delta x}
$$

$d$ 是面板上的 `Damping`。Laplacian 使用九點公式，讓漣漪保持圓形：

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

## 9. 水面的反射、折射和焦散

程式位置：`src/render/Water.cpp`、`assets/shaders/water.frag`、`caustics.vert`。

### 天空的反射和折射

啟動時，程式把天空畫進 cubemap（每面 1024×1024）。`Scene reflection` 或 `Scene refraction` 關閉時，水面直接用反射或折射向量查詢 cubemap。

### 場景的反射和折射

1. **反射 pass。** 鏡頭對水面鏡射，解析度是視窗的一半，並用 clip plane 移除水面以下的物件。單純鏡射會讓三角形的正反面顛倒，所以影像同時上下翻轉，取樣時再翻回來。
2. **折射 pass。** 使用原本的鏡頭和完整解析度，移除水面以上的物件，同時保留深度。
3. **合成。** 水面 shader 沿著反射向量走一段固定距離，投影回畫面後讀取反射影像。折射方向由 Snell 定律求得；shader 使用折射深度，反覆 2 次找出光線碰到水底的位置，再讀取折射影像。

兩個 pass 的 clip plane 都多保留一小段，避免波谷露出空隙。水越深，折射的顏色越接近深紫色。

反射率 $F$ 使用非偏振光的精確 Fresnel 公式。設 $c=\cos\theta_i$、$g=\sqrt{\eta^{-2}-1+c^2}$，其中 $\eta$ 是視線這一側和另一側的折射率比：

$$
F=\frac12\left(\frac{g-c}{g+c}\right)^2\left(1+\left(\frac{c(g+c)-1}{c(g-c)+1}\right)^2\right)
$$

$g^2\le0$ 時為全反射。從水上看時，反射的比例是 $0.12+0.75F$，這是配合畫風的調整。

水面還加上岸邊的泡沫、浪頭的泡沫、漣漪的亮線、波谷的網點和太陽的反光。鏡頭低於水面時，會改用水下的計算方式。

### 焦散

1. 把一張 288×288 格的水面網格放在海面上。
2. 每個頂點依水面法線折射陽光，算出光線落在海底的位置。
3. 把變形後的網格畫進 1024×1024 的貼圖。每個像素的亮度是「原本的面積 ÷ 落地後的面積」。落地面積就是貼圖的一個 texel，所以 shader 只需要計算來源座標的導數。
4. 使用加法混合，讓重疊的光相加，再做一次小範圍的模糊。

場景 shader 把這張貼圖投影到水面下的物件。亮紋會受到三種波的影響。

## 10. 一個 frame 的繪圖順序

程式位置：`App::render`。

1. 計算這個 frame 的繪圖清單。
2. 更新 shadow map（2048×2048）。
3. 更新漣漪的斜率、高度圖和焦散。
4. 繪製反射影像和折射影像。
5. 把不透明的場景和天空畫進 HDR framebuffer。第一張貼圖儲存線性 HDR 顏色，第二張儲存世界座標的法線。
6. 繪製水面。
7. 用深度和法線繪製描邊。
8. 繪製粒子。描邊在粒子之前，所以煙會蓋住後方的線條。
9. 計算 bloom，再執行衝刺效果、tone mapping 和 sRGB 轉換。
10. 執行 FXAA。
11. 繪製面板或遊戲介面。

## 11. 黃昏漫畫風格

### 分階上色和網點

程式位置：`assets/shaders/style.glsl`。

光照強度是 half-Lambert：$l=0.5\,(N\cdot L)+0.5$。陰影中的 $l$ 最多是 0.42。

1. $l$ 在 0.55 到 0.57 之間切換，形成兩個色塊。亮面偏暖色，暗面偏紫色。
2. 網點排列在旋轉 45 度的方格上，格寬 6 像素。網點的半徑隨著變暗而增加，並稍微延伸到亮面。
3. 面向太陽的輪廓加上一圈橘色的邊光。

金屬、岩石和地形使用同一組函式，再加上各自的細節。粒子也使用這組函式，所以煙團和場景的風格一致。

### 陰影

太陽光使用正投影的 shadow map。陰影貼圖的位置會對齊 texel。取樣時沿法線偏移，再做 3×3 PCF。

### 描邊

程式位置：`assets/shaders/post_outline.frag`。

描邊有兩個來源：

- **深度。** 透視投影時，平面上的 $1/z$ 在畫面上是線性的。因此 $1/z$ 的二次差分在平面上等於零，和平面的角度無關，只有真正的深度落差才會產生線條。正投影時改用 $z$。
- **法線。** 線寬兩側的法線夾角夠大時，畫出摺痕。

程式在四個方向檢查，並只把深度線畫在較近的物件上。線條隨距離淡出。

### FXAA

FXAA 處理完成後的畫面。Shader 比較中心和四個角落的亮度，找出邊緣的方向，再沿著邊緣取樣和混合。如果較長的模糊超出原本的亮度範圍，就改用較短的模糊。

### 衝刺效果

程式位置：`assets/shaders/post_final.frag`。

- **速度線（預設）。** 依極座標把畫面切成許多扇形，用亂數決定哪些扇形出現，每秒重畫 12 次。
- **放射模糊。** 往畫面中心取樣 14 次。
- **色散扭曲。** 畫面向內彎曲，紅、綠、藍使用不同的彎曲量。

## 12. 貼圖技術

程式位置：`src/render/SceneRenderer.cpp`、`assets/shaders/scene.frag`。

- **岩石 normal map。** 程式產生一張 256×256 的 normal map。高度由 Voronoi 切面和三層雜訊組成，再用差分算出法線。模型沒有合適的 UV，所以使用 triplanar mapping：從三個軸向取樣，依法線的四次方加權混合。這個 normal map 用於岩石和隧道。
- **地形材質。** Shader 用 triplanar 雜訊混合草地斑塊、沙紋、岩層和水邊的潮濕帶，並依坡度和高度切換。
- **投影式車頭燈。** 車頭燈是一個投影貼圖聚光燈。Shader 把世界座標乘上燈的 view-projection 矩陣，再讀取 512×512 的光斑貼圖。貼圖裡是火車頭的剪影和放射光線。亮度依距離和表面角度衰減。車頭燈沒有自己的 shadow map，所以光線會穿過障礙物。
- **貼圖動畫位移。** 高度圖和波動方程式的結果在 vertex shader 中讀取，直接移動水面的頂點。

## 13. 像素碎裂

程式位置：`assets/shaders/scene.glsl`、`ParticleSystem::shatter`。

被打倒的海怪會碎成方塊。模型空間切成邊長約 1.1 的立方體，每個立方體用雜訊得到一個消失的時刻：

$$
m=0.999\,\bigl(0.35\,\mathrm{patch}+0.65\,\mathrm{hash}\bigr)-a
$$

$a$ 從 0 增加到 1。$m<0$ 的立方體整塊消失，即將消失的立方體會發光。陰影 pass 使用相同的函式，所以影子也會同步碎裂。同時，粒子系統會放出方形碎片。

## 14. 程式化建模

程式位置：`src/core`。

- **L-system 棕櫚樹。** 第一組規則 $T\to F{+}T$ 展開 7 次，長出樹幹。接著 $T$ 變成樹冠，每片葉子再由 $L\to S\,v\,L$ 展開 6 次。Turtle 解讀符號：`F` 是樹幹、`+` 是彎曲、`S` 是葉片、`v` 是下垂、`[` 和 `]` 儲存並恢復狀態。場景使用 4 種不同參數的樹。
- **Loop subdivision。** 海怪和 Boss 的頭部由低面數的控制網格產生，可以細分 0 到 3 次。新的邊點是 $\tfrac38(a+b)+\tfrac18(c+d)$。舊頂點移到 $(1-n\beta)v+\beta\sum v_j$，其中 $\beta=\tfrac1n\left(\tfrac58-\left(\tfrac38+\tfrac14\cos\tfrac{2\pi}{n}\right)^2\right)$。邊界保持固定。顏色記錄在面的角落，所以不同顏色的分界線在細分後仍然清楚。
- **參數化模型。** 燈塔、棕櫚樹、岩石和島嶼都由一組參數產生。例如燈塔的參數是高度、半徑和條紋數，岩石的參數是大小、粗糙度和亂數種子。相同的參數一定得到相同的模型。
- **旋轉體。** 燈塔、浮標和許多火車零件使用 `lathe()`，把輪廓繞 Y 軸旋轉。
- **島嶼。** 島嶼使用沿海岸線排列的極座標網格。高度由三座山峰、分形雜訊和階梯狀的地形組成。草地、沙地和岩石的分界會切開三角形，所以邊界是平順的線條。
- **岩石。** 岩石是擾動後的橢球面點集的凸包。
- **擠出。** 海怪和 Boss 從基本的控制網格擠出部位，左右對稱。

各細分等級的三角形數（包含眼睛等不細分的零件）：

| 等級 | 海怪 | Boss 頭部 |
| --- | --- | --- |
| 0 | 2,744 | 2,736 |
| 1 | 3,716 | 4,128 |
| 2（預設） | 7,604 | 9,696 |
| 3 | 23,156 | 31,968 |

## 15. 粒子系統

程式位置：`src/render/ParticleSystem.cpp`、`assets/shaders/particle.frag`。

粒子在 CPU 上模擬，最多 20,000 個，記憶體只在啟動時配置一次。每一步依重力和阻力更新：$v\leftarrow (v-g\,\Delta t)\,e^{-k\Delta t}$。所有粒子用一次 instanced draw call 繪製。

| 種類 | 用途 | 畫法 |
| --- | --- | --- |
| 煙團 | 蒸汽、水霧、爆炸 | 圓形的邊緣加上起伏，內部使用半球法線和分階上色。先快速膨脹，再縮小消失。 |
| 水滴 | 落水的水花 | 依速度拉長，落回水面時會激起真正的漣漪。 |
| 火花 | 爆炸 | 使用加法混合，依速度拉長。 |
| 碎片 | 像素碎裂、寶箱和被射掉的墨汁 | 方形，分段縮小。 |

火花以外的粒子由遠到近排序。Fragment shader 自己比較場景深度，並在接近物件時淡出，所以煙團和地面的交界沒有明顯的切線。

## 16. 選取和拖曳

程式位置：`src/core/Picking.cpp`。

Core profile 沒有 `GL_SELECT`。程式把滑鼠位置轉回世界座標的射線，再和控制點的包圍球求交，選擇最近的一個。

拖曳時，射線和一個固定的平面求交。平常使用通過控制點的水平面；按住 Ctrl 時使用面向鏡頭的垂直平面，只取高度的變化。俯視時，垂直平面和視線平行，所以改用畫面上下方向的移動量。

## 17. 效能

### 使用的技巧

| 技巧 | 作法 | 如何觀察 |
| --- | --- | --- |
| Instancing | 同一種樹、岩石和枕木只用一次 draw call。 | 切換 `Instancing`。 |
| 視錐剔除 | 用包圍球測試 6 個平面。反射和折射 pass 另外測試 clip plane。 | 切換 `Frustum culling`，並觀察 `culled`。 |
| 細節層次（LOD） | 棕櫚樹有 984 和 276 個三角形的兩種模型，距離鏡頭約 130 單位時切換。變近和變遠的界線相差 16 單位，所以樹不會在邊界上閃爍。 | 切換 `Level of detail`，並觀察三角形數。 |
| 靜態陰影快取 | 連續 20 個 frame 沒有改變的物件，只畫進另一張深度貼圖一次。之後每個 frame 複製這張貼圖，再加上移動中的物件。 | 火車停止時，draw call 會再減少。 |
| 略過深水 | 水面不透明，所以鏡頭高於水面 8 單位時，主畫面不畫水面下 8 單位以下的部分。折射 pass 仍然會畫。 | 沒有開關。`SceneRenderer::skipDeepWater` 可以關閉。 |
| 水面網格分塊剔除 | 352×352 格的水面分成 22×22 塊，只畫視錐內的部分。分塊也讓 GPU 更容易重複使用算過的頂點。 | 沒有開關。 |
| 非均勻水面網格 | 靠近原點的格子較小，遠方的格子較大。 | 沒有開關。 |
| 半解析度反射 | 反射影像只有四分之一的像素。 | 沒有開關。 |
| 焦散降頻 | 焦散每秒更新約 30 次，和高度圖的速度相同。 | 沒有開關。 |
| 自適應取樣 | 見第 7 節。 | 切換 `Adaptive rails`。 |

用預設的環繞視角示範 instancing 時，主畫面的 draw call 從 424 次降到 46 次，三角形數不變。

### 量測結果

開發環境沒有獨立顯示卡，下列數字使用 **Mesa llvmpipe 軟體繪圖器**量測。數字是每個 frame 的 CPU 時間（單執行緒），解析度為 640×360，取 60 個 frame 的平均。軟體繪圖器的頂點成本特別高，所以這些數字只能比較改善的比例，不能代表實際顯示卡的速度。

表中的「前」和「後」是最後一次最佳化之前和之後。這次最佳化包含靜態陰影快取、略過深水、水面分塊剔除、焦散網格從 400×400 格減到 288×288 格、焦散降頻，以及霧的顏色不再計算看不見的雲。

| 項目（毫秒） | 遠景 前 | 遠景 後 | 車上 前 | 車上 後 | 岸邊 前 | 岸邊 後 |
| --- | --- | --- | --- | --- | --- | --- |
| 陰影 | 79.6 | 10.3 | 84.9 | 8.9 | 81.1 | 9.8 |
| 反射 | 60.5 | 60.1 | 9.4 | 9.2 | 51.3 | 45.5 |
| 折射 | 76.7 | 74.5 | 26.2 | 24.2 | 90.0 | 73.1 |
| 焦散、高度圖和漣漪 | 123.0 | 47.0 | 137.6 | 46.7 | 127.1 | 42.2 |
| 主場景 | 149.0 | 106.6 | 48.4 | 33.5 | 100.1 | 48.4 |
| 水面 | 168.7 | 173.2 | 61.3 | 41.0 | 82.1 | 61.3 |
| 後處理 | 31.0 | 32.0 | 31.7 | 32.5 | 32.3 | 29.6 |
| **整個 frame** | **697.2** | **512.8** | **408.1** | **205.1** | **572.5** | **317.4** |

- 陰影 pass 的三角形從 260,560 個降到 39,748 個，draw call 從 43 次降到 24 次（遠景，火車行駛中）。
- 焦散網格的三角形從 320,000 個降到 165,888 個。
- 遠景看得到整個水面，所以水面分塊剔除沒有幫助。

我們用六個視角比較前後的截圖。除了焦散光紋的細節略有不同，畫面沒有明顯差異。開啟和關閉陰影快取的截圖完全相同，編輯軌道之後也一樣。

## 18. 評分項目對照表

「示範方式」只列出重點，完整步驟在[使用手冊](USER_MANUAL.md)第 5 節。

### 基本軌道系統

| 評分項目 | 功能 | 程式位置 | 示範方式 |
| --- | --- | --- | --- |
| User Interface with top-down view | 正投影俯視視角 | `src/app/Camera.cpp` | 按 2。 |
| User Interface with train view | 車上視角 | `Camera.cpp`、`Train::riderFrame` | 按 3。 |
| Add, move, and remove control points | 面板按鈕、滑鼠拖曳、座標輸入 | `src/ui/EditorPanel.cpp`、`src/core/Picking.cpp` | 拖曳紅色球，按 `Add point`、`Delete point`。 |
| Save and load the control points | 課程的文字格式 | `Track::load`、`Track::save` | 按 `Save` 和 `Load`。 |
| A track with C1/G1 | $C^2$ B-spline、$C^1$ Cardinal | `src/world/Track.cpp` | 切換 `Curve`。 |
| Have a train | 火車頭、客車、守車和轉向架 | `src/world/Train.cpp`、`src/core/ModelsTrain.cpp` | 按空白鍵。 |
| Have ground | 島嶼和海底 | `src/core/ModelsIsland.cpp` | 直接觀察。 |
| Slider to control the speed of the train | `Speed`，範圍 0 到 60 | `EditorPanel.cpp` | 拖曳 `Speed`。 |
| Arc-Length Parameterization | Gauss 求積、查表和 Newton 迭代 | `Track::paramAt` | 載入 `uneven_flat.txt`，切換 `Arc length`。 |

### 水面

| 評分項目 | 功能 | 程式位置 | 示範方式 |
| --- | --- | --- | --- |
| Height maps | 200 張動畫高度圖 | `src/render/HeightMapSequence.cpp` | 只開啟 `Height map`。 |
| Sine waves | 6 個方向的正弦波 | `water_surface.glsl` | 只開啟 `Sine waves`。 |
| Wave equation | 512×512 的 GPU 模擬 | `src/render/WaterSim.cpp`、`ripple_step.frag` | 只開啟 `Wave equation`，再點選海面。 |
| Sky mapping refraction and reflection | 天空 cubemap | `src/render/Sky.cpp`、`water.frag` | 關閉 `Scene reflection` 和 `Scene refraction`。 |
| Multi-passed scenic refraction and reflection | 反射 pass 和折射 pass | `src/render/Water.cpp`、`water.frag` | 開啟同樣兩個項目。 |
| Caustics effect | 折射網格的面積比 | `caustics.vert`、`caustics.frag` | 在淺水處切換 `Caustics`。 |

### 進階項目

| 評分項目 | 功能 | 程式位置 | 示範方式 |
| --- | --- | --- | --- |
| Really cool shaders 1 | 漫畫風格的水面、泡沫和反光 | `water.frag` | 看海面和岸邊。 |
| Really cool shaders 2 | 像素碎裂 | `scene.glsl`、`scene.frag` | 在遊戲中打倒海怪。 |
| Really cool shaders 3 | 三種衝刺效果 | `post_final.frag` | 按住 Shift，切換 `Dash effect`。 |
| Really cool shaders 4 | 黃昏天空和分層的雲 | `sky.glsl` | 用環繞視角看天空。 |
| Hack rendering 1 | Instancing | `src/gfx/Mesh.cpp` | 切換 `Instancing`。 |
| Hack rendering 2 | 視錐剔除 | `src/core/Frustum.cpp`、`SceneRenderer::draw` | 切換 `Frustum culling`。 |
| Hack rendering 3 | 靜態陰影快取 | `SceneRenderer::updateStaticShadows` | 停下火車，觀察 draw call。 |
| Hack rendering 4 | 棕櫚樹的 LOD | `WorldRenderer::updateDetail` | 把鏡頭拉遠，切換 `Level of detail`。 |
| Hack rendering 5 | 水面分塊剔除、略過深水、半解析度反射 | `src/render/IndexGrid.cpp`、`Water.cpp`、`SceneRenderer.cpp` | 見第 17 節的量測。 |
| NPR 1 | 分階上色和邊光 | `style.glsl` | 看物件的亮面和暗面。 |
| NPR 2 | 陰影網點 | `style.glsl` | 靠近陰影面。 |
| NPR 3 | 螢幕空間描邊 | `post_outline.frag` | 切換 `Ink outline`，調整 `Line width`。 |
| Very Advanced Texturing 1 | Triplanar normal mapping | `scene.frag`、`SceneRenderer.cpp` | 靠近海邊的岩石。 |
| Very Advanced Texturing 2 | 投影貼圖車頭燈 | `scene.frag`、`SceneRenderer.cpp` | 在隧道裡切換 `Headlight`。 |
| Very Advanced Texturing 3 | 在 vertex shader 讀取高度貼圖 | `water.vert`、`water_surface.glsl` | 點選海面，看漣漪改變水面的形狀。 |
| Parametric Instancing | 參數化的樹、岩石、燈塔和島嶼 | `src/core/ModelsNature.cpp`、`ModelsIsland.cpp` | 比較不同島嶼上的物件。 |
| Sweep Objects | 鐵軌、枕木、支架和隧道 | `src/core/Sweep.cpp`、`src/world/TrackMesh.cpp` | 拖曳控制點，看網格重建。 |
| Subdivision | Loop subdivision | `src/core/Subdivision.cpp` | 調整 `Subdivision`，再進入遊戲。 |
| Other Modeling Methods 1 | L-system 棕櫚樹 | `src/core/LSystem.h`、`ModelsNature.cpp` | 靠近島上的樹。 |
| Other Modeling Methods 2 | 雜訊地形和地形切割 | `ModelsIsland.cpp`、`WorldRenderer.cpp` | 看島嶼的地形和隧道入口。 |
| Other Modeling Methods 3 | 旋轉體、凸包和自適應取樣 | `ModelsBasic.cpp`、`ModelsNature.cpp`、`Track.cpp` | 看燈塔和岩石，切換 `Adaptive rails`。 |
| Particle system 1 | 蒸汽和爆炸的卡通煙團 | `src/render/ParticleSystem.cpp`、`particle.frag` | 看煙囪，或在遊戲中擊中目標。 |
| Particle system 2 | 會激起漣漪的水花 | `ParticleSystem.cpp`、`WaterSim.cpp` | 點選海面。 |
| Particle system 3 | 火花和方形碎片 | `ParticleSystem.cpp` | 在遊戲中打倒海怪。 |
| Animation Techniques 2 | 能量守恆的重力模式 | `Train::advanceByPhysics` | 載入 `big_drop.txt`，開啟 `Gravity`。 |
| Animation Techniques 3 | 多節車廂、轉向架和乘客舉手 | `Train.cpp`、`ModelsTrain.cpp` | 載入 `uneven_flat.txt` 看轉向架，載入 `big_drop.txt` 看乘客。 |
| Something cool 1 | Boss 的大浪打斷軌道，玩家拖曳控制點修復 | `src/game/BossFight.cpp` | 進行到 Boss 戰。 |
| Something cool 2 | 跟著軌道彎曲的隧道 | `buildTunnel`、`cutTunnel` | 移動山附近的控制點。 |
| Something cool 3 | 不會翻轉的座標框架 | `Track::rebuildUps` | 載入 `sea_loop.txt` 和 `corkscrew.txt`。 |
| Something cool 4 | 程式合成的音效和音樂 | `src/app/Audio.cpp` | 進行遊戲。 |
| Artistic points 1 | 統一的黃昏色盤 | `style.glsl`、`sky.glsl` | 直接觀察。 |
| Artistic points 2 | 漫畫的線條、網點和速度線 | `post_outline.frag`、`style.glsl` | 直接觀察。 |
| Artistic points 3 | 卡通風格的火車、海怪和島嶼 | `src/core/Models*.cpp` | 直接觀察。 |
| Artistic points 4 | 配合畫風的煙團和水花 | `particle.frag` | 看煙囪，點選海面。 |
| Make it a game | 三個階段、計分和勝負 | `src/game` | 按 Tab。 |

## 19. 自動測試

執行 `ctest --test-dir build/release --output-on-failure`。Windows 使用 `ctest --test-dir build/vs2022 -C Release --output-on-failure`。

測試包含曲線和弧長、火車間距和重力、網格的正確性、鏡頭、射線選取和水波高度。`test_assets` 會載入每個軌道檔，並檢查自製軌道的彎道半徑、上方向的連續性和自我碰撞。

## 20. 已知限制

- 車頭燈沒有陰影，光線會穿過牆壁。
- 棕櫚樹和岩石的群組不會逐一剔除，岩石也沒有依距離降低細節（LOD）。
- 水面不會反射或折射粒子。
- 反射和折射使用螢幕空間的近似。被擋住或在畫面外的物件不會出現，畫面邊緣可能稍微失真。
- 漂浮的物件只跟著正弦波起伏，不會跟著漣漪移動。
- 波動方程式沒有考慮島嶼，漣漪會穿過陸地。
- 焦散假設海底是平面，所以在斜坡上的位置只是近似。
- 島上的樹和岩石只避開啟動時的軌道。使用者自訂的軌道可能會穿過樹木。
- 陰影貼圖主要涵蓋中央的島嶼附近，遠方的島嶼可能沒有陰影。
- 兩個轉向架之間的軌道半徑太小時，車廂無法保持剛性，會改用弧長距離。
- 程式不會檢查使用者的軌道是否和自己相交。
