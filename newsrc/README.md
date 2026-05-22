# sgf2gif — Linux CLI 版

将 SGF（Smart Game Format）围棋 / 连珠棋谱文件转换为带动画效果的 GIF 图片。

从 Windows GDI+ 原版移植，**纯 C++ 命令行工具**，所有渲染在内存中完成，除 giflib 和 FreeType 外无外部图形库依赖。

## 依赖

| 软件包 | 用途 |
|--------|------|
| `libgif-dev` (giflib 5.x) | GIF89a 动画编码（LZW 压缩、全局调色板） |
| `libfreetype-dev` | CJK 字形渲染（标题中的中文） |
| glibc（内置 iconv） | GB2312 / GBK → UTF-8 转码 |

```bash
# Debian / Ubuntu
sudo apt install libgif-dev libfreetype-dev

# 建议安装一款 CJK 字体
sudo apt install fonts-wqy-zenhei
```

## 编译

```bash
cd newsrc
make
```

产物：`sgf2gif`。

## 用法

```
sgf2gif [选项] <输入.sgf>
```

| 选项 | 默认值 | 说明 |
|------|--------|------|
| `-d, --delay MS` | 50 | 每步之间的延迟（毫秒） |
| `-n, --numbers N` | 1 | 最近 N 步在棋子上显示手数（0 = 不显示） |
| `-s, --start N` | 1 | 从第 N 步开始渲染 |
| `-e, --end N` | 全部 | 渲染到第 N 步为止 |
| `-c, --cell-size N` | 23 | 格子像素宽度（15–50） |
| `-o, --output FILE` | 输入.gif | 输出 GIF 路径 |
| `-h, --help` | — | 显示帮助 |

```bash
./sgf2gif 棋谱.sgf                        # 转换整盘棋局
./sgf2gif -d 100 -n 3 棋谱.sgf            # 慢速动画，显示最近 3 步手数
./sgf2gif -s 50 -e 150 棋谱.sgf           # 仅第 50–150 步
./sgf2gif -c 30 -o 输出.gif 输入.sgf       # 自定义格子大小和输出位置
```

## 架构概览

程序按**管线**组织，每次调用 `convert()` 按顺序执行以下阶段：

```
SGF 文件
  → parseSGF()          解析 → Game 结构体
  → putStone() × N      在 board[][] 数组上重放棋局
  → drawBoardBackground()  木纹背景（单纯形噪声）
  → drawLabels()           标题 + 座标标注
  → drawAllCells()         完整棋盘帧（帧 0）
  → 逐手 diff  → drawCell()  → 各 cell 帧（差异帧）
  → ColorQuantizer         共享 256 色调色板（中位切分）
  → GifWriter              GIF89a 动画输出（giflib）
→ 输出 GIF
```

### 模块一览

| 文件 | 职责 |
|------|------|
| `main.cc` | CLI 入口、参数解析、管线编排 |
| `sgf_parser.h/cc` | SGF 文件解析器（手写下推解析器） |
| `game_engine.h/cc` | 围棋提子逻辑 + 连珠落子 + 劫规则 |
| `board_renderer.h/cc` | 棋盘渲染：木纹背景、网格线、棋子、座标标注 |
| `image_buffer.h/cc` | RGBA 像素缓冲区 + 绘图原语（直线、反锯齿圆、内嵌 5×8 ASCII 字体） |
| `gif_writer.h/cc` | 通过 giflib 写入 GIF89a 动画（全局调色板、帧偏移、无限循环） |
| `color_quantizer.h/cc` | 中位切分颜色量化（八叉树，改写自 Windows 原版 `Quantize.cpp`） |
| `text_renderer.h/cc` | FreeType 文字渲染（CJK 回退）+ iconv GB2312→UTF-8 转码 |
| `simplexnoise1234.h/cc` | Simplex 噪声，用于棋盘木纹背景 |

## 关键算法

### 1. SGF 解析（`sgf_parser.cc`）

手写**单遍下推解析器**，一个索引指针 `i` 从左到右扫描文件内容。跳过 SGF 文件头 `(;`，然后进入属性读取循环：

```
while i < size 且 src[i] != ')':
    跳过空白、';'、'('
    读取属性名（大写字母 A–Z）
    按属性名分发处理
```

支持的属性：`GM`（游戏类型，Go=1 / Renju=4）、`SZ`（棋盘大小，限制在 [3, 27]）、`AB`/`AW`（布石）/ `B`/`W`（行棋）、`PB`/`PW`/`BR`/`WR`（棋手信息）、`KM`（贴目）、`RE`（结果）、`C`（注释，转码为 UTF-8 后输出至控制台）。

座标解析（`readMove`）：`[ab]` → x='a'-'a'=0, y='b'-'a'=1。`tt` 约定俗成表示 pass（超出 19×19 范围）。

### 2. 围棋提子（`game_engine.cc`）

**气检测（`hasLiberty`）**：递归 DFS 深度优先搜索，检查 `(x, y)` 处的棋块是否至少有一口气。`visited` 数组（`bool[MAX_BOARD_SIZE][MAX_BOARD_SIZE]`）标记已访问的棋子；若找到任何相邻空点即返回 true。

**提子（`tryCapture`）**：对四邻接点逐一调用 `hasLiberty`。若某邻接块无气，则遍历整个 `flags` 网格，将所有已标记的交点设为 `None`，并返回被提走的棋子数量。若恰好被提走 1 子，则通过输出参数 `(capX, capY)` 记录位置（用于劫检测）。

**劫检测**：一次落子后，若（a）恰好提走 1 子，（b）刚落下的棋块恰好只有一口气，且（c）该气即为刚被提走棋子的位置 → 标记该位置为“劫禁点”，对手的下一步不能落在该位置。落子前会在 `putStoneWeiqi` 中进行**劫预检查**：若目标位置等于当前劫禁点，则该落子被拒绝（返回 false）。

### 3. 棋盘背景——单纯形噪声木纹（`board_renderer.cc`）

对棋盘矩形内的每个像素 `(i, j)`：

```
x = i * sx + 1 + x0
y = j * sy + 1 + y0
v = 0
for k in 1..4:                         # 4 个八度
    m = 2^k                            # 每八度频率翻倍
    v += SimplexNoise1234::noise(x·m, y·m) / m   # 幅度减半
v = (v + 1.0) * 0.5                    # 归一化到 [0, 1]

r = v * 30 + 230                        # 范围: [230, 260] → 实际裁切至 255
g = v * 15 + 207                        # 范围: [207, 222]
b = v * 8  + 120                        # 范围: [120, 128]
SetPixel(i, j, RGB(r, g, b))
```

`x0, y0, sx, sy` 每次运行时随机生成，产生独特木纹。基础色 (230, 207, 120) 经过精心调校，确保每个颜色分量即使在噪声峰值下也不超过 255，保证 GIF 安全调色板下无裁切伪影。

### 4. 差异帧 GIF 构造（`main.cc`）

整个过程中最重要的算法，每个相邻帧只包含发生变化的格子：

**阶段 1 — 初始棋盘图像：**
1. 在整板尺寸的内存位图上绘制木纹背景、标题和座标标注
2. 放置所有布石（`addition=true`）
3. 快进：在 `board[][]` 数组上重放第 1 步到 `startMove-1` 步的着法（更新游戏状态，但不生成帧）
4. 构建 `num_to_index` 映射：`num_to_index[k]` = `moves[]` 数组中第 k 个实际落子的位置（0 号元素为哑值 -1）
5. 将所有格子绘制到全板位图上 → 创建首帧 `CxImage`（延迟 100ms，后改为 150ms）

**阶段 2 — 逐手差异帧：**
对每一手（直到 `endMove`）：

1. **保存棋盘快照：** `memcpy(preBoard, board, ...)`
2. **落子：** 调用 `putStone()`。若成功（非 pass，非 setup stone），则 `num++` 并更新 `num_to_index`
3. **计算差异：** 遍历整个棋盘；凡是 `preBoard[i][j] != board[i][j]` 的交点均为“变化点”，并放入 `vector<Cross> changes`。排序规则：
   - **新落子**（`preBoard == None`）：插入 changes 头部 → 新子先于提子绘制
   - **被提子**（`board == None`）：追加到 changes 尾部
4. **为每个变化点生成 cell 尺寸的帧：**
   - **擦除旧手数**（仅在每手的首个变化点执行）：找到 `num - g_options.numbers` 步之前的棋子，将该 cell 在 `hBmpCell` 上重新渲染（**不画数字**，先绘制木纹背景，再画该位置的棋子），创建一个 `CW()×CW()` 大小的 CxImage 帧，用 `SetOffset(...)` 定位到该棋子的棋盘坐标，延迟 = 0
   - **绘制变化后的 cell**：在 `hBmpCell` 上渲染背景 + 新棋局状态 + 可选手数，创建一个 `CW()×CW()` 大小的 CxImage 帧（带偏移，延迟 = 0）
   - **设置上一帧的延迟**（仅在每手的首个变化点执行）：该手序列的首帧延迟设为 150ms；后续各手延迟使用用户设置的延迟（默认 50ms）
5. **最后一帧**：延迟设为 400ms，在 GIF 循环回到开头前以视觉方式标记终局

**为什么采用 cell 尺寸的帧？** GIF 的“处置方式”（disposal method = keep，保留）配合帧偏移，使得新的 cell 图像只覆盖上一帧发生变化的像素，而棋盘其余部分保持可见。这比全板帧更紧凑，也比基于差异的压缩方案更容易实现。

**帧延迟语义：**
- **0ms 延迟**用于同一手内的中间 cell 帧：这些非零延迟帧以最短渲染时间显示，形成视觉上的“同时更新”（或接近同时，取决于 GIF 浏览器的最大帧率）
- **用户设置的延迟**（默认 50ms）用于各手之间：控制动画速度
- **150ms** 用于第一手显示：让观者有时间观察初始局面
- **400ms** 用于最后一帧：循环回到开头前的暂停

### 5. 颜色量化（`color_quantizer.cc`）

改写自 Windows 版的 `Quantize.cpp`（Jeff Prosise, 1996–1997），使用**八叉树中位切分算法**，接口适配为可移植的 raw RGB 数据输入（替代原版 Windows DIB 句柄）。

1. **收集所有帧：** 将所有 CxImage 帧的 RGB 像素数据送入 `ColorQuantizer::processImage()`，在 RGB 空间建立三维颜色直方图
2. **生成调色板：** `ColorQuantizer(256, 8)` 请求 256 色调色板，每通道 8 位精度。`getPalette()` 提取中位切分结果到 `RGBColor[256]`
3. **构建反向查表：** `buildPaletteLookup()` 生成 32×32×32 查找表，将每个 5-bit RGB 三元组映射到最近调色板索引（欧氏距离）。用于后续像素到索引的快速映射
4. **写入 GIF：** `GifWriter` 通过 `EGifPutScreenDesc()` 显示写入全局调色板（768 字节）、GIF 文件头和逻辑屏幕描述符，然后逐帧写入 8 位索引像素数据

**为什么需要共享调色板：** GIF 中所有帧必须使用同一全局颜色表（或各自局部颜色表，但全局更简洁）。中位切分量化器共同处理所有帧的像素数据，在 256 种颜色中选出整个动画最优的集合，而非按帧单独选择。

### 6. 文字渲染（`text_renderer.cc` + `image_buffer.cc`）

采用**混合策略**：
- **ASCII 字符**（手数、座标标注）：使用内嵌 5×8 位图字体（95 个字形，覆盖 ASCII 0x20–0x7E），调用 `setPixel()` 直接写入像素缓冲区
- **非 ASCII 字符**（中文标题）：`drawText()` 自动委托给 `TextRenderer`，后者使用 FreeType 加载系统 CJK 字体，按 Unicode 码点逐个渲染字形，并采用反锯齿 alpha 混合写入

**编码转码（`legacyToUTF8()`）：**
1. 用 `isValidUTF8()` 判断字符串是否为合法 UTF-8
2. 若非 UTF-8，用 `iconv` 尝试 GBK → UTF-8（GBK 是 GB2312 的超集，多数旧 SGF 文件均适用）
3. 若 iconv 返回错误，返回原始字符串（界面不会崩溃）

兜底策略：若未安装 CJK 字体（`TextRenderer::ready() == false`），非 ASCII 字符仍会以 `?` 显示，不会导致程序崩溃。

### 7. 劫规则（`game_engine.cc`）

劫禁止立即回提一子，使局面恢复到上一手之前的状态。检测逻辑：

1. **落子后：** 遍历四邻接点，累计被提走的棋子数量（`totalCaptured`），并记录单子提吃的位置（若恰好 `totalCaptured == 1`）
2. **若恰好 1 子被提：** 计算刚落下的棋块有多少口气（`countGroupLiberties()`）。若恰好只有一口气，且该气的位置正好是刚被提走棋子的位置 → 标记 `ko->active = true`，以被提棋子的坐标作为禁止位置
3. **下一手之前：** 若 `ko->active` 且目标落子位置 `(x, y)` 等于 `(ko->x, ko->y)`，则**拒绝该落子**（返回 false）。任何其他落子（或多子提吃）都会 `ko->clear()` 重置劫状态

## 与 Windows 原版的区别

| | Windows 原版 | Linux CLI 版 |
|---|---|---|
| 图形接口 | GDI / GDI+ | 纯内存 RGBA 缓冲区 |
| GUI | 对话框选择文件 + 配置选项 | 纯命令行参数 |
| GIF 库 | CxImage（内置 LZW） | giflib（系统库） |
| 中文字体 | 通过 GDI 使用系统字体 | FreeType 渲染 CJK 字形 |
| 编码处理 | 系统区域设置 | iconv GB2312→UTF-8 转码 |
| 单文件结构 | 一个 `sgf2gif.cc`（约 1450 行） | 模块化：8 个头文件 + 8 个实现文件 |

## 许可证

GNU General Public License v2。见项目根目录下的 `LICENSE` 文件，或原始 Windows 版 `sgf2gif/` 目录中的许可文本。
