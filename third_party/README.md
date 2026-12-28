# 第三方函式庫版本

全部以原始碼放在這裡一起編譯。升級時請整個資料夾替換，並更新這張表。

| 函式庫 | 版本 | 來源 commit | 授權 |
| --- | --- | --- | --- |
| GLFW | 3.4 | `7b6aead9fb88b3623e3b3725ebb42670cbe4c579` | zlib |
| glad | 2.0.8（產生器） | 以 `--api gl:core=4.1 --extensions GL_KHR_debug,GL_EXT_texture_filter_anisotropic c` 產生 | 產生碼為 WTFPL/CC0，Khronos 規格為 Apache-2.0 |
| GLM | 1.0.3 | `8d1fd52e5ab5590e2c81768ace50c72bae28f2ed` | MIT |
| Dear ImGui | 1.92.9b | `f1cc2ae15e53a861a874c3034aae6798fde194ab` | MIT |
| stb_image / stb_image_write | 2.34 / 1.19 | `21866938dc8288aec83f31bb02e655a0d3847cd7` | MIT 或 public domain |
| miniaudio | 0.11.26 | `877ea4a7c2601c7b0f2a44e83dfac42e6470fea6` | MIT-0 或 public domain |

只保留編譯需要的檔案：GLFW 去掉 docs、examples、tests；ImGui 只留 GLFW 與 OpenGL 3 後端。
