# 海上列車 Sea Train

電腦圖學 Final Project：卡通風格的海上雲霄飛車射擊遊戲，合併 P3（軌道）與 P4（水面）。

程式啟動時是編輯模式，可以設計軌道、駕駛火車、調整水面。按 Tab 進入遊戲：收集寶物、打海怪，最後迎戰 Boss。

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

## 目錄

| 路徑 | 內容 |
| --- | --- |
| `src/` | 我們自己寫的程式 |
| `assets/` | Shader、水波貼圖和軌道檔 |
| `tests/` | 自動測試 |
| `third_party/` | 第三方函式庫，版本見 [third_party/README.md](third_party/README.md) |
| `docs/` | 使用手冊、技術文件和架構規劃 |
| `P3/`、`P4/`、`Final Project Grading.doc` | 老師給的規格、template 與評分表 |
