# 海上列車技術文件

本文件說明「海上列車」的演算法、繪圖流程和評分項目的對應位置。操作方式請看[使用手冊](USER_MANUAL.md)。

程式使用 C++17、OpenGL 4.1 core 和 GLSL 410。沒有沿用課程的 template，也沒有載入任何外部的 3D 模型；所有模型都由程式產生。唯一的外部素材是課程提供的 200 張水波高度圖。第三方函式庫的版本記在 [third_party/README.md](../third_party/README.md)。

世界座標是右手系，+Y 向上。水面是 $y=0$，海底是 $y=-18$。

![啟動時的群島和軌道](images/world.jpg)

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

這個矩陣除了三條對角線，左下和右上的角落也各有一個 1，所以不能直接使用 Thomas 演算法。程式把矩陣寫成 $A=T+uv^{\mathsf T}$，其中 $u=(-4,0,\dots,0,1)^{\mathsf T}$、$v=(1,0,\dots,0,-\tfrac14)^{\mathsf T}$，$T$ 是三對角矩陣。先用 Thomas 演算法解 $Ty=6P$ 和 $Tq=u$，再用 Sherman–Morrison 公式合併：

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

掃掠用於鐵軌、枕木、支架的橫梁、隧道的內壁和地板。鯨魚的肋骨和 Boss 的觸手也沿曲線掃掠，但是半徑會變化。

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

波長從 8.5 到 46，方向各不相同，主要的波向是 15 度和 −20 度。$\omega$ 使用深水波的色散關係，所以長波跑得比較快。斜率由解析微分得到。網格太粗，無法表現某個波長時，該波的振幅會淡出，避免鋸齒。

浪峰的泡沫由「到浪峰的距離」決定。設 $u$ 是沿著主要波向的水平距離。浪峰的斜率是零，所以離浪峰的距離大約是：

$$
\delta\approx\left|\frac{\partial h/\partial u}{\partial^2h/\partial u^2}\right|
$$

$\delta$ 小於線寬，而且二次導數是負值時，就畫泡沫，再用雜訊撕成一段一段。坡面另外分成面向太陽、背向太陽和浪峰三種色調。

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

![由左到右：正弦波、高度圖、波動方程式](images/waves.jpg)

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

程式位置：`caustics.vert`、`caustics.frag`、`scene.frag` 的 `applyCaustics`、`src/render/FocusArea.cpp`。

淺水底的亮線網紋由折射後的光線計算，沒有使用預先畫好的圖案。

**範圍。** 貼圖無法用足夠的解析度涵蓋整片海，所以只畫鏡頭正在看的正方形範圍。中心是視線和海面的交點，半邊長是 $32\cdot2^{k/2}$（$k=0,\dots,4$）。中心會對齊格點，所以鏡頭小幅移動時不需要重畫。近處的陰影貼圖也使用同一個範圍。

1. 把 288×288 格的網格放在範圍內的海面上。
2. 每個頂點依水面法線折射陽光，得到方向 $r$。平靜水面的折射方向是 $r_0$。光線在深度 $D=7$ 的平面上，被波浪推開的距離是

$$
s=\frac{r_{xz}}{-r_y}(D+h)-\frac{r_{0,xz}}{-r_{0,y}}D
$$

3. 頂點移動 $s$ 之後畫進 1024×1024 的貼圖。每個像素的亮度是「原本的面積 ÷ 移動後的面積」。重疊的光使用加法混合，再做一次小範圍的模糊。

貼圖記錄的是光線**進入水面的位置**。場景 shader 從水下的點 $P$ 沿著 $r_0$ 往回走，找到入水的位置再查詢貼圖：

$$
q=P_{xz}-r_{0,xz}\frac{P_y}{r_{0,y}}
$$

因此斜坡、岩石側面和支架上的亮紋也落在合理的位置。

上色分成兩階。亮度超過 1.15 時，加上淡淡的光暈。亮度超過 $\max(1.45,\;1.35\,\bar E)$ 時，畫成亮線，其中 $\bar E$ 是附近約 2 單位的平均亮度，由 mipmap 取得。這個條件會排除大浪造成的大片亮區，只留下光線真正交會的地方。亮紋隨深度變淡，陰影中只保留 12%。

![左邊有焦散，右邊沒有](images/caustics.jpg)

## 10. 一個 frame 的繪圖順序

程式位置：`App::render`。

1. 計算這個 frame 的繪圖清單。
2. 更新遠處和近處的太陽陰影貼圖，以及車頭燈的陰影貼圖。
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
2. 網點排列在旋轉 45 度的方格上。視窗高度是 720 時，格寬是 6 像素，其他高度會等比例縮放。網點的半徑隨著變暗而增加，並稍微延伸到亮面。
3. 面向太陽的輪廓加上一圈橘色的邊光。
4. 背對太陽的暗面再加一階較亮的紫色補光，所以暗處的形狀仍然容易辨認。平坦地面上的陰影不受影響。

金屬、岩石和地形使用同一組函式，再加上各自的細節。粒子也使用這組函式，所以煙團和場景的風格一致。

### 天空

程式位置：`sky.glsl`、`skybox.frag`。

天空是幾層波浪狀的色帶，加上扁平的雲和太陽。每一個色階都用 `fwidth` 求出一個像素的寬度，只在這個寬度內漸變，所以邊緣平滑，而且清晰度和視窗相同。背景逐像素計算；cubemap 只用在水面的反射和折射。

### 陰影

太陽有兩張 2048×2048 的陰影貼圖。遠處的一張涵蓋全部五座島，一個 texel 是 0.29 單位。近處的一張涵蓋鏡頭正在看的範圍，一個 texel 是 0.06 到 0.17 單位。Shader 優先使用近處的貼圖，在它的邊緣逐漸換成遠處的貼圖。貼圖的位置會對齊 texel。取樣時沿法線偏移，再做 3×3 PCF。

車頭燈使用一張 512×512 的透視陰影貼圖，每 3 個 frame 更新一次。貼圖和畫它的矩陣一起保存，所以沒有更新的 frame 也會查到正確的位置。

### 描邊

程式位置：`assets/shaders/post_outline.frag`。

描邊有兩個來源：

- **深度。** 透視投影時，平面上的 $1/z$ 在畫面上是線性的。因此 $1/z$ 的二次差分在平面上等於零，和平面的角度無關，只有真正的深度落差才會產生線條。正投影時改用 $z$。
- **法線。** 線寬兩側的法線夾角夠大時，畫出摺痕。

程式在四個方向檢查，並只把深度線畫在較近的物件上。線條隨距離淡出，寬度跟著視窗高度縮放。

### FXAA

FXAA 處理完成後的畫面。Shader 比較中心和四個角落的亮度，找出邊緣的方向，再沿著邊緣取樣和混合。如果較長的模糊超出原本的亮度範圍，就改用較短的模糊。

### 衝刺效果

程式位置：`assets/shaders/post_final.frag`。

- **速度線（預設）。** 依極座標把畫面切成許多扇形，用亂數決定哪些扇形出現，每秒重畫 12 次。
- **放射模糊。** 往畫面中心取樣 14 次。
- **色散扭曲。** 畫面向內彎曲，紅、綠、藍使用不同的彎曲量。

### 準星周圍的網點開口

程式位置：`style.glsl` 的 `aimOpening`。

自己的火車和煙擋住準星時，會變成網點，露出後面的目標。設 $\mathbf a$ 是準星的方向，$\mathbf e$ 是從鏡頭到片段的單位向量，開口的程度是 $\operatorname{smoothstep}(0.982,\,0.997,\,\mathbf a\cdot\mathbf e)$。Shader 把它當成網點的面積，網點蓋住的像素直接 `discard`。因為沒有使用半透明，所以不需要排序，深度和描邊也維持正確。

## 12. 貼圖技術

程式位置：`src/render/SceneRenderer.cpp`、`assets/shaders/scene.frag`。

- **岩石 normal map。** 程式產生一張 256×256 的 normal map。高度由 Voronoi 切面和三層雜訊組成，再用差分算出法線。模型沒有合適的 UV，所以使用 triplanar mapping：從三個軸向取樣，依法線的四次方加權混合。這個 normal map 用於岩石和隧道口的岩壁。
- **地形材質。** Shader 用 triplanar 雜訊混合草地斑塊、沙紋、岩層和水邊的潮濕帶，並依坡度和高度切換。
- **投影式車頭燈。** 車頭燈是一個投影貼圖聚光燈。Shader 把世界座標乘上燈的 view-projection 矩陣，再讀取 512×512 的光斑貼圖。貼圖裡是火車頭的剪影和放射光線。亮度依距離和表面角度衰減，並用自己的陰影貼圖判斷是否被擋住。
- **貼圖動畫位移。** 高度圖和波動方程式的結果在 vertex shader 中讀取，直接移動水面的頂點。

### 隧道岩壁的視差遮蔽貼圖

程式位置：`scene.frag` 的 `caveRelief` 和 `reliefLight`、`SceneRenderer.cpp` 的 `makeCaveTexture`。

岩壁的幾何只有平滑的拱形，石塊的凹凸來自一張程式產生的 512×512 貼圖。貼圖用 Voronoi 切出不規則的石塊，每一塊有自己的高度和傾斜。RGB 存放法線，A 存放高度。最高的石塊和裂縫底部相差 0.75 單位。

1. 用切線、副切線和法線把視線轉換到牆面的座標。
2. 從牆面往裡面一步一步前進，直到視線低於高度貼圖。步數是 4 到 44。視線越斜、距離越近，步數越多。
3. 在最後兩步之間做線性內插，得到交點，再用交點的座標讀取顏色和法線。
4. 從交點分別朝太陽和車頭燈再走 14 步。被其他石塊擋住的地方就是陰影。

高度貼圖的 mipmap 層級由位移前的座標計算。位移後的座標在石塊邊緣不連續，如果直接用它的微分，每塊石頭的邊緣都會出現雜點。視差在距離 45 到 80 單位之間逐漸消失，遠處只剩下法線貼圖。

![左邊有視差，右邊只有法線貼圖](images/parallax.jpg)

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

### Metaball 和 marching cubes

程式位置：`src/core/MarchingCubes.cpp`、`src/game/InkDrops.cpp`。

海怪和 Boss 的墨汁是會融合的液體。每一顆球的場是 $f(d)=(1-d^2/R^2)^3$，$d\ge R$ 時等於 0，其中 $R$ 是球半徑的 1.75 倍。所有的場相加，等於 $(1-1/1.75^2)^3\approx0.3055$ 的地方就是表面，所以單獨一顆球的半徑維持不變，靠近的球會連在一起。

1. 把場會互相影響的球分成一組，每組有自己的格子。
2. 只計算球的範圍內的格點。
3. 依照格子的八個角在內或在外，得到 256 種情形之一，查表得到三角形。
4. 在格子的邊上做線性內插得到頂點。同一條邊的頂點由相鄰的格子共用。
5. 法線是場的梯度的反方向，所以表面平滑。

256 種情形的表在啟動時從立方體的六個面推導出來。同一個面有兩個對角在內時，一律當成分開，所以相鄰的格子之間不會有裂縫。一團墨汁有七顆球，在開發環境的 CPU 上每個 frame 需要 0.21 毫秒。

![三組墨汁，距離越來越近，逐漸融合](images/ink.jpg)

### 細分等級的三角形數

各細分等級的三角形數（包含眼睛等不細分的零件）：

| 等級 | 海怪 | Boss 頭部 |
| --- | --- | --- |
| 0 | 2,744 | 2,736 |
| 1 | 3,716 | 4,128 |
| 2（預設） | 7,604 | 9,696 |
| 3 | 23,156 | 31,968 |

![Showcase 並排顯示四個等級](images/levels.jpg)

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

## 16. 觸手和海鷗

### 觸手的反向運動學

程式位置：`src/core/IkChain.cpp`、`src/game/Tentacle.cpp`、`src/game/BossFight.cpp`。

Boss 發動大浪之前，前方的觸手會舉高，打在火車附近的鐵軌上，並鉤住鐵軌。姿勢由 FABRIK（Aristidou 和 Lasenby，2011）求解。一條觸手從根部到末端有 25 節。每次迭代先把末端放到目標上，從末端往根部依固定長度拉回每個關節；再把根部放回原位，從根部往末端做一次。

- 每一節的長度固定，相鄰兩節的夾角有上限。超過上限時，方向會移到上限圓錐上最接近的位置。
- 目標超出長度時，觸手會朝目標伸直。
- 夾角的限制可能讓迭代卡住。這時改從一條圓弧重新開始。長度為 $L$、弦長為 $c$ 的圓弧，半張角 $x$ 滿足 $\sin x/x=c/L$，用二分法求出。

平常揮動的姿勢和打擊鐵軌之間的過渡，是移動求解的目標，不是混合兩條曲線，所以觸手的長度不會改變。觸手的網格是沿曲線掃掠的圓形，截面方向使用 parallel transport，所以吸盤不會繞著觸手打轉。

`test_ik` 用 1,000 個隨機目標測試，其中 984 個的誤差在 0.05 以內，其餘在 0.11 以內。

![Boss 的觸手和周圍的墨汁泡泡](images/tentacles.jpg)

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

島嶼、燈塔、火車、海怪和 Boss 都是障礙物。閃避的力量另外計算，不會被其他規則抵消。水花、槍聲和爆炸會讓附近的海鷗受驚：對齊和凝聚的權重降低，並加上遠離危險的力量，3.5 秒後恢復。

身體朝著重力與轉彎加速度的合力傾斜。翅膀分成上臂和翼尖兩段，翼尖延後 1.2 弧度，所以翅膀往上抬時會彎曲。海鷗分成三個 instanced 模型，每個 pass 只用 3 次 draw call。更新整群海鷗平均需要 0.017 毫秒。

![海鷗群近照](images/gulls.jpg)

## 17. 遊戲規則和鏡頭

### Boss 的位置

程式位置：`src/game/BossLogic.cpp`。

Boss 要留在玩家看得到的地方。遊戲開始時，程式在海面上每隔 7 單位取一點，保留離軌道和島嶼適當距離的候選位置。之後假設火車維持目前的速度，在未來 9 秒內取樣 7 次機槍的位置，計算每個候選位置的平均成本。成本包含距離、偏離行進方向的角度、槍管仰角的限制，以及視線上的島嶼。

Boss 浮出後至少停留 10 秒。移動能明顯降低成本時，牠才會潛入海中，再從新的位置浮出。

下表使用啟動時的軌道，火車速度是 24，從 6 個起點各模擬 115 秒：

| 指標 | 沒有預測 | 有預測 |
| --- | --- | --- |
| Boss 在行進方向 60 度以內 | 27% | 69% |
| Boss 在火車後方 | 55% | 10% |
| 滑鼠不動時 Boss 在畫面裡 | 13% | 97% |

最後一列也包含追蹤鏡頭的改進。

### 追蹤鏡頭

程式位置：`src/game/ChaseCamera.cpp`。

滑鼠沒有往其他方向移動時，鏡頭會慢慢轉向 Boss、弱點或需要修復的控制點，最快是每秒 0.96 弧度。玩家把準星移向另一側時，引導的強度以 $e^{-12t}$ 很快降到 0，所以玩家隨時都能取得控制權。

### 難度和最高分

三種難度的數值都放在 `src/game/Difficulty.h` 的表格裡，規則和畫面上的提示讀取同一個表格。最高分存在執行檔旁邊的文字檔，讀取時會略過損壞的行。

## 18. 選取和拖曳

程式位置：`src/core/Picking.cpp`。

Core profile 沒有 `GL_SELECT`。程式把滑鼠位置轉回世界座標的射線，再和控制點的包圍球求交，選擇最近的一個。再點一次重疊的控制點，會選取後面的另一個。

透視投影的一個像素在距離 $d$ 的寬度是 $2d/(P_{11}h)$，其中 $P_{11}$ 是投影矩陣的元素，$h$ 是視窗高度。控制點的半徑至少是 9 像素，所以拉遠之後仍然點得到。俯視視角的軌道、方向箭頭和編號圓盤用 2D 繪圖畫在場景上，大小以像素為單位。

拖曳時，射線和一個固定的平面求交。平常使用通過控制點的水平面；按住 Ctrl 時使用面向鏡頭的垂直平面，只取高度的變化。俯視時，垂直平面和視線平行，所以改用畫面上下方向的移動量。

### 復原和重做

程式位置：`src/world/TrackHistory.cpp`。

每一步儲存全部控制點和曲線種類，最多 200 步。沒有正在進行的編輯時，程式會比較目前的軌道和最後一步，不同才新增一步。因此一次拖曳只算一步，也不需要在每個編輯功能裡分別記錄。

## 19. 效能

### 使用的技巧

| 技巧 | 作法 | 面板的開關 |
| --- | --- | --- |
| Instancing | 同一種樹、岩石、枕木、車輪和海鷗只用一次 draw call。 | `Instancing` |
| 視錐剔除 | 用包圍球測試 6 個平面。反射和折射 pass 另外測試 clip plane。 | `Frustum culling` |
| 細節層次（LOD） | 棕櫚樹有 984 和 276 個三角形的兩種模型，距離鏡頭約 130 單位時切換。變近和變遠的界線相差 16 單位，所以樹不會在邊界上閃爍。 | `Level of detail` |
| 自適應取樣 | 見第 7 節。 | `Adaptive rails` |
| 靜態陰影快取 | 連續 20 個 frame 沒有改變的物件，只畫進另一張深度貼圖一次。之後每個 frame 複製這張貼圖，再加上移動中的物件。遠處和近處的陰影貼圖各有一張快取。 | `Cached static shadows` |
| 略過深水 | 水面不透明，所以鏡頭高於水面 8 單位時，主畫面不畫水面下 8 單位以下的部分。折射 pass 仍然會畫。 | `Skip deep water` |
| 水面網格分塊剔除 | 352×352 格的水面分成 22×22 塊，只畫視錐內的部分。 | `Water tile culling` |
| 半解析度反射 | 反射影像只有四分之一的像素。 | `Half-size reflection` |
| 焦散降頻 | 焦散每秒更新約 30 次，和高度圖的速度相同。鏡頭移到新的範圍時會提早更新。 | `Caustics at 30 Hz` |
| 非均勻水面網格 | 靠近原點的格子較小，遠方的格子較大。 | 沒有開關 |

### 量測方法

執行 `SeaTrain --benchmark`，或在 `Performance` 觀察即時的數字。程式位置是 `App::runBenchmark`、`src/render/GpuTimer.cpp` 和 `src/render/PerformanceTricks.cpp`。

- 量測共 12 輪：全部開啟、每次關閉一項（9 輪）、全部關閉、再次全部開啟。每一輪使用相同的場景和鏡頭路徑，並關閉垂直同步。
- GPU 時間使用 `GL_TIME_ELAPSED` 查詢。查詢放進佇列，結果準備好才讀取，所以 CPU 不需要等待 GPU。
- 最後一輪重複第一輪，兩者的差距就是量測誤差。

### 量測結果

開發環境沒有獨立顯示卡。下表使用 **Mesa llvmpipe 軟體繪圖器**，解析度是 640×360，每輪 20 個 frame。Draw call 和三角形數和硬體無關，但是毫秒數不能代表實際顯示卡的速度。

| 量測 | 每個 frame 的時間（毫秒） | Draw call | 三角形 |
| --- | ---: | ---: | ---: |
| 全部開啟 | 216 | 170 | 1,155,136 |
| 關閉 Instancing | 213 | 939 | 863,642 |
| 關閉 Frustum culling | 224 | 202 | 1,379,494 |
| 關閉 Level of detail | 223 | 142 | 1,262,462 |
| 關閉 Adaptive rails | 219 | 170 | 1,263,728 |
| 關閉 Cached static shadows | 221 | 184 | 1,295,776 |
| 關閉 Skip deep water | 220 | 170 | 1,154,736 |
| 關閉 Water tile culling | 219 | 170 | 1,289,164 |
| 關閉 Half-size reflection | 214 | 168 | 1,148,799 |
| 關閉 Caustics at 30 Hz | 216 | 170 | 1,179,620 |
| 全部關閉 | 275 | 2,875 | 2,040,809 |
| 再次全部開啟 | 212 | 168 | 1,149,098 |

- 全部開啟時，draw call 是全部關閉時的 6%，三角形是 57%，時間少了 21%。
- 前後兩次「全部開啟」相差 2%，所以單獨關閉一項的時間差大多在誤差範圍內。
- 關閉 `Instancing` 時三角形比較少，因為每一棵樹會分別做視錐剔除。開啟時，同一組物件只要有一部分在畫面內，就會全部送出。
- `Skip deep water` 和 `Half-size reflection` 節省的是像素的計算，所以三角形數幾乎不變。

## 20. 評分項目對照表

「示範方式」只列出重點，完整步驟在[使用手冊](USER_MANUAL.md)第 5 節。

### 基本軌道系統

| 評分項目 | 功能 | 程式位置 | 示範方式 |
| --- | --- | --- | --- |
| User Interface with top-down view | 正投影俯視視角，顯示軌道線、方向和控制點編號 | `src/app/Camera.cpp`、`src/ui/TrackOverlay.cpp` | 按 2。 |
| User Interface with train view | 車上視角 | `Camera.cpp`、`Train::riderFrame` | 按 3。 |
| Add, move, and remove control points | 面板按鈕、滑鼠拖曳、座標輸入，可以復原和重做 | `src/ui/EditorPanel.cpp`、`src/core/Picking.cpp`、`src/world/TrackHistory.cpp` | 拖曳紅色球，按 N 新增、Delete 刪除，再按 Ctrl+Z 復原。 |
| Save and load the control points | 課程的文字格式 | `Track::load`、`Track::save` | 按 `Save` 和 `Load`。 |
| A track with C1/G1 | $C^2$ B-spline、通過控制點的 $C^2$ 曲線、$C^1$ Cardinal | `src/world/Track.cpp` | 切換 `Curve`。 |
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
| Caustics effect | 折射網格的面積比，畫成亮線網紋 | `caustics.vert`、`caustics.frag`、`scene.frag` | 在淺水處切換 `Caustics`。 |

### 進階項目

| 評分項目 | 功能 | 程式位置 | 示範方式 |
| --- | --- | --- | --- |
| Really cool shaders 1 | 漫畫風格的水面、泡沫和反光 | `water.frag` | 看海面和岸邊。 |
| Really cool shaders 2 | 像素碎裂 | `scene.glsl`、`scene.frag` | 在 `Showcase` 按 `Shatter`，或在遊戲中打倒海怪。 |
| Really cool shaders 3 | 三種衝刺效果 | `post_final.frag` | 按住 Shift，切換 `Dash effect`。 |
| Really cool shaders 4 | 黃昏天空和分層的雲 | `sky.glsl` | 用環繞視角看天空。 |
| Really cool shaders 5 | 準星周圍的網點開口 | `style.glsl`、`scene.frag` | 在遊戲中把準星移到自己的車廂上。 |
| Hack rendering 1 | Instancing | `src/gfx/Mesh.cpp` | 切換 `Instancing`。 |
| Hack rendering 2 | 視錐剔除 | `src/core/Frustum.cpp`、`SceneRenderer::draw` | 切換 `Frustum culling`。 |
| Hack rendering 3 | 靜態陰影快取 | `SceneRenderer.cpp` | 切換 `Cached static shadows`，觀察三角形數。 |
| Hack rendering 4 | 棕櫚樹的 LOD | `WorldRenderer::updateDetail` | 把鏡頭拉遠，切換 `Level of detail`。 |
| Hack rendering 5 | 水面分塊剔除、略過深水、半解析度反射、焦散降頻 | `src/render/IndexGrid.cpp`、`Water.cpp`、`SceneRenderer.cpp` | 在 `Performance` 逐項切換，看每個 pass 的長條圖。 |
| Hack rendering 6 | GPU 計時和自動量測 | `src/render/GpuTimer.cpp`、`src/app/Benchmark.cpp` | 執行 `SeaTrain --benchmark`。 |
| NPR 1 | 分階上色和邊光 | `style.glsl` | 看物件的亮面和暗面。 |
| NPR 2 | 陰影網點 | `style.glsl` | 靠近陰影面。 |
| NPR 3 | 螢幕空間描邊 | `post_outline.frag` | 切換 `Ink outline`，調整 `Line width`。 |
| Very Advanced Texturing 1 | Triplanar normal mapping | `scene.frag`、`SceneRenderer.cpp` | 靠近海邊的岩石。 |
| Very Advanced Texturing 2 | 投影貼圖車頭燈 | `scene.frag`、`SceneRenderer.cpp` | 在隧道裡切換 `Headlight`。 |
| Very Advanced Texturing 3 | 在 vertex shader 讀取高度貼圖 | `water.vert`、`water_surface.glsl` | 點選海面，看漣漪改變水面的形狀。 |
| Very Advanced Texturing 4 | 視差遮蔽貼圖和石縫的陰影 | `scene.frag`、`SceneRenderer.cpp` | 在隧道裡切換 `Parallax rock`。 |
| Parametric Instancing 1 | 參數化的樹、岩石、燈塔和島嶼 | `src/core/ModelsNature.cpp`、`ModelsIsland.cpp` | 比較不同島嶼上的物件。 |
| Parametric Instancing 2 | 依照軌道和地形排列的鯨骨拱門 | `ModelsTunnel.cpp`、`src/world/Earthworks.cpp` | 載入 `three_tunnels.txt`，比較六個洞口。 |
| Sweep Objects | 鐵軌、枕木、支架、隧道、肋骨和觸手 | `src/core/Sweep.cpp`、`src/world/TrackMesh.cpp`、`ModelsTunnel.cpp`、`src/game/Tentacle.cpp` | 拖曳控制點，看網格重建。 |
| Subdivision | Loop subdivision | `src/core/Subdivision.cpp` | 在 `Showcase` 開啟 `Compare levels 0 to 3` 和 `Wireframe`。 |
| Other Modeling Methods 1 | L-system 棕櫚樹 | `src/core/LSystem.h`、`ModelsNature.cpp` | 靠近島上的樹。 |
| Other Modeling Methods 2 | 雜訊地形，會依照軌道改變 | `ModelsIsland.cpp`、`src/world/Earthworks.cpp` | 載入 `archipelago.txt`，拖曳島上的控制點，看山、路塹和隧道更新。 |
| Other Modeling Methods 3 | 旋轉體、凸包和自適應取樣 | `ModelsBasic.cpp`、`ModelsNature.cpp`、`Track.cpp` | 看燈塔和岩石，切換 `Adaptive rails`。 |
| Other Modeling Methods 4 | Metaball 和 marching cubes | `src/core/MarchingCubes.cpp`、`src/game/InkDrops.cpp` | 進行到第二幕，看海怪吐出的墨汁。 |
| Particle system 1 | 蒸汽和爆炸的卡通煙團 | `src/render/ParticleSystem.cpp`、`particle.frag` | 看煙囪，或在遊戲中擊中目標。 |
| Particle system 2 | 會激起漣漪的水花 | `ParticleSystem.cpp`、`WaterSim.cpp` | 點選海面。 |
| Particle system 3 | 火花和方形碎片 | `ParticleSystem.cpp` | 在遊戲中打倒海怪。 |
| Animation Techniques 1 | 反向運動學的觸手 | `src/core/IkChain.cpp`、`src/game/Tentacle.cpp` | 進行到 Boss 戰。大浪出現之前，觸手會打在鐵軌上。 |
| Animation Techniques 2 | 能量守恆的重力模式 | `Train::advanceByPhysics` | 載入 `big_drop.txt`，開啟 `Gravity`。 |
| Animation Techniques 3 | 多節車廂、轉向架和乘客舉手 | `Train.cpp`、`ModelsTrain.cpp` | 載入 `uneven_flat.txt` 看轉向架，載入 `big_drop.txt` 看乘客。 |
| Animation Techniques 4 | 海鷗群（boids） | `src/world/Flock.cpp`、`src/core/ModelsGull.cpp` | 點選海鷗下方的海面，牠們會散開再聚集。 |
| Animation Techniques 5 | 車輪滾動和曲柄滑塊連桿 | `src/world/TrainParts.cpp` | 把鏡頭拉近火車頭的側面，`Speed` 調到 5。 |
| Something cool 1 | Boss 的大浪打斷軌道，玩家拖曳控制點修復 | `src/game/BossFight.cpp` | 進行到 Boss 戰。 |
| Something cool 2 | 軌道穿山時自動產生隧道 | `src/world/Earthworks.cpp` | 移動山附近的控制點。 |
| Something cool 3 | 不會翻轉的座標框架 | `Track::rebuildUps` | 載入 `sea_loop.txt` 和 `corkscrew.txt`。 |
| Something cool 4 | 程式合成的音效和音樂 | `src/app/Audio.cpp` | 進行遊戲。 |
| Something cool 5 | 一鍵插入垂直迴圈 | `Track::insertLoop` | 選取控制點，按 `Insert loop`。 |
| Artistic points 1 | 統一的黃昏色盤 | `style.glsl`、`sky.glsl` | 直接觀察。 |
| Artistic points 2 | 漫畫的線條、網點和速度線 | `post_outline.frag`、`style.glsl` | 直接觀察。 |
| Artistic points 3 | 卡通風格的火車、海怪和島嶼 | `src/core/Models*.cpp` | 直接觀察。 |
| Artistic points 4 | 配合畫風的煙團和水花 | `particle.frag` | 看煙囪，點選海面。 |
| Make it a game | 標題畫面、三種難度、三個階段、暫停選單、結算和最高分 | `src/game`、`src/ui` | 啟動程式，按 Enter。 |

## 21. 自動測試

執行 `ctest --test-dir build/release --output-on-failure`。Windows 使用 `ctest --test-dir build/vs2022 -C Release --output-on-failure`。

一共有 19 個測試。GitHub Actions 每次都會在 Windows 上用 Visual Studio 2022 建置並執行全部測試。

| 範圍 | 測試 | 檢查的內容 |
| --- | --- | --- |
| 軌道 | `test_track`、`test_assets` | 弧長、連續性、座標框架、插入迴圈，以及每個軌道檔的彎道半徑和自我碰撞。 |
| 火車 | `test_train`、`test_trainparts` | 車廂間距、重力、車輪轉角和連桿長度。 |
| 模型 | `test_models`、`test_tunnel`、`test_marching_cubes` | 網格封閉、面的方向、隧道的淨空。 |
| 動畫 | `test_ik`、`test_flock` | 觸手的長度和角度上限、海鷗不穿過地形。 |
| 水面和鏡頭 | `test_water`、`test_focus`、`test_camera` | 浪高、焦散的範圍、鏡頭不低於地面。 |
| 編輯器 | `test_picking`、`test_editor` | 選取、復原和重做、量測報表。 |
| 遊戲 | `test_game`、`test_boss`、`test_boss_view`、`test_round` | 規則、Boss 的位置，以及用電腦玩家玩完整局。 |
| 音效 | `test_synth` | 合成的聲音不會破音。 |

## 22. 已知限制

### 水面和光影

- 水面不會反射或折射粒子。
- 反射和折射使用螢幕空間的近似。被擋住或在畫面外的物件不會出現，畫面邊緣可能稍微失真。
- 波動方程式沒有考慮島嶼，漣漪會穿過陸地。漂浮的物件只跟著正弦波起伏，不會跟著漣漪移動。
- 焦散只出現在鏡頭附近，最遠是 128 單位。所有深度共用深度 7 的聚焦結果，所以很淺或很深的地方，亮紋的銳利程度只是近似。
- 遠處的陰影範圍依啟動時的場景設定。軌道拉到五座島之外時，那裡可能沒有陰影。海鷗沒有陰影。
- 視差只改變岩壁裡面的樣子，岩壁的輪廓仍然是平滑的拱形。

### 軌道和模型

- 兩個轉向架之間的軌道半徑太小時，車廂無法保持剛性，會改用弧長距離。
- 動輪固定在火車頭的車身上，不會像轉向架一樣轉向，所以在急彎中會稍微偏離鐵軌。
- 程式不會檢查使用者的軌道是否和自己相交。插入的迴圈也不會避開地形。
- `Interpolating` 使用均勻的參數。控制點的間距差異很大時，曲線會往外甩。
- 隨機拖曳控制點 400 次的測試中，有 1 次地形伸進火車的空間。那次的軌道貼近地面並且翻轉。
- 棕櫚樹和岩石的群組不會逐一剔除，岩石也沒有依距離降低細節（LOD）。

### 遊戲

- 很短的軌道沒有足夠的空間讓 Boss 留在前方。例如 `loop0.txt` 在速度 24 時，Boss 約有一半的時間在後方。
- Boss 離軌道太遠，或中間隔著島嶼時，觸手會改成拍打海面。
- 觸手打擊鐵軌只是預告動畫，不會讓火車扣血。
- 難度的數值由電腦玩家測試，不等於真人的感受。
