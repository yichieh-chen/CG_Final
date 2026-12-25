# 海上列車 Sea Train

電腦圖學 Final Project：卡通風格的海上雲霄飛車射擊遊戲，合併 P3（軌道）與 P4（水面）。

目前是專案骨架：會開啟一個 OpenGL 4.1 視窗並列出函式庫版本，還沒有遊戲內容。架構、進度順序與評分對應見 [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)。

## 編譯與執行

函式庫原始碼都在 repo 裡，不用另外安裝，也不用連網下載。

**Windows**：需要 Visual Studio 2022（含「使用 C++ 的桌面開發」）與 CMake 3.21 以上。

```
cmake --preset vs2022
cmake --build --preset vs2022-release
build\vs2022\Release\SeaTrain.exe
```

也可以用 Visual Studio 開啟 `build/vs2022/SeaTrain.sln`，或直接用「開啟資料夾」。

**Linux**：需要 X11 與 OpenGL 的開發套件（Ubuntu：`xorg-dev libgl-dev`）。

```
cmake --preset release
cmake --build --preset release
./build/release/SeaTrain
```

加上 `--screenshot out.png` 會畫幾個 frame、存成圖片後結束。

## 目錄

| 路徑 | 內容 |
| --- | --- |
| `src/` | 我們自己寫的程式 |
| `third_party/` | 第三方函式庫，版本見 [third_party/README.md](third_party/README.md) |
| `docs/` | 架構與技術文件 |
| `P3/`、`P4/`、`Final Project Grading.doc` | 老師給的規格、template 與評分表 |
