# GXDE 小埃同学 · GXDE AI See

> **拖一下，世界就到你手边。**

**GXDE 小埃同学** 是 GXDE 桌面的常驻 AI 助手与拖拽中枢。
它把「拖拽」变成贯穿整个桌面的动作：拖到 **传送门**，选一个窗口，内容就落进那个窗口的输入框；
拖到 **内容工厂**，按类型分词、提链接、翻译、OCR、加待办、问小埃；拖进 **暂存区**，东西先放着，随时再拖出去。

> 当前状态：**0.1.0 初版**，可安装试用。设计文档见 [docs/PLAN.md](docs/PLAN.md)。

---

## ✨ 它能做什么

### 🌀 传送门 Portal

- 拖起文件 / 文字 / 图片时，右下角淡入紧凑面板（Qt Quick + GXTK7，毛玻璃、置顶、不进 dock、不抢焦点）。
  默认约 420×184：传送门、暂存区提示与一行内容工厂；拖入内容时内容工厂才展开动作，
  暂存区有货时常显的则是 320 宽的列表面板，不再占掉小半个屏幕。
- 把内容拖到「传送门」上：
  - GXDE 合成器（提供 `org.gxde.Portal`）：桌面**爆炸平铺**，拖到窗口缩略图上松手；
  - X11 / treeland / 其他 wlroots 合成器：**最小化全部窗口**，传送门左侧以网格列出刚才展开的窗口，
    拖到窗口图标上停留片刻即激活该窗口，继续拖进去松手；离开传送门区域则恢复原来的窗口状态。
- 落点是**原生 drop**，直接落进那个窗口的输入框 / 拖放区。
- 不是剪贴板 + Ctrl+V：目标窗口收到的是一次真正的拖放，落点就是鼠标位置。

### 🗂 暂存区

- 文件、文字、图片都能暂存；复选框、缩略图、名称、关闭按钮。
- 拖动排序、拖出到任意 App、拖进传送门；从暂存区跃迁后条目仍然保留。
- 高度随内容增长，最高 1/3 屏，超出滚动；可手调、可固定。
- 文件消失自动清理；重启后恢复（JSON 持久化）。

### 🔧 内容工厂

拖动时按内容类型出现在面板下方，朝有空间的方向展开：

| 类型 | 动作 |
| --- | --- |
| 文本 / Office | 打开、分词、提取链接、翻译、朗读、添加到待办、问问小埃 |
| 图片 | 打开、OCR、提取文字、提取主色、生成描述、添加到待办、问问小埃 |
| 音频 | 打开、转文字、时长/码率信息、添加到待办、问问小埃 |
| 其他 | 打开、添加到待办、问问小埃 |

### ✅ 待办

可选置顶、可拖动、不进任务栏的小窗口；和暂存区共用一套列表交互。

### 💬 小埃同学 Chat

- 启动 Chat 后显示独立托盘图标；关闭窗口会隐藏到托盘，点击图标或右键「显示 Chat」可恢复。
  右键「退出 Chat」会停止正在运行的对话和 AI Core，销毁 Chat 窗口及 WebEngine 页面以释放内存；
  传送门、暂存区和待办继续工作，需要时可从启动器或「问问小埃」重新打开 Chat。
- 后端是 [GXDE AI Core](https://gitee.com/GXDE-OS)（`gxde-ai-core --acp`，ACP 协议）：
  每个对话对应一个 AI Core 会话，由它负责模型调用、上下文压缩和工具执行。
- 账号用 AI Core 的供应商账号（DeepSeek、Kimi、通义等预设，或自定义 OpenAI 兼容 /
  Anthropic / Gemini 端点），API Key 由 AI Core 存在系统密钥环里、与命令行共用；
  小埃同学的设置页只是这些账号的配置前端。旧版保存在配置文件里的 Key 会自动迁移。
- 工具调用（执行命令、改文件、MCP 等）在对话里以确认气泡询问，窗口不在前台时发桌面通知；
  标题栏可切换权限模式：每次确认 / 自动允许编辑 / 全部自动允许 / 只读。
- 主 Agent 可以用 `invoke_agent` 委派子任务，内置只读代码调查、通用实现与 Core 文档助手；
  子 Agent 默认沿用当前供应商账号。独立只读子任务最多两路并行，可能写文件的任务顺序执行。
  可展开子 Agent 卡片查看进度、内部工具的命令与输出、最终结果；取消父会话会停止子任务。
  子任务内部审批仍由用户确认，其文件改动纳入父会话的 Code 回滚记录。
- 多步骤任务由模型主动调用任务工具维护看板，显示进行中、待处理、已完成、受阻和取消状态；
  看板位于输入框上方，可折叠并跟随会话与历史保存。适用于各家支持工具调用的模型。
- 需要用户补充需求、范围或关键偏好时，模型应使用 `ask_user` 展示提问卡片；
  「全部自动允许」也会等待用户回答，不把自动工具授权当作需求答案。
- 多对话管理、流式输出、Markdown、代码块。多个聊天和 Code 会话可以同时运行；
  切换会话不会打断后台任务，停止、重试和工具审批只作用于对应会话。
- 切换会话时保留各自未发送的文字和附件；聊天 / Code 模式切换会恢复该模式上次打开的会话。
- 输入框左侧「+」可手动选择文件 / 图片作为附件；也可以直接把文件拖进窗口。
- 设置里的「传送门快捷入口」可以关闭「拖拽时自动唤起传送门」；关闭后仍可从
  应用菜单或 `gxde-ai-see --show` 手动打开面板，暂存区有内容时常显的列表不变。
- 编辑消息、重试、从任意消息 fork：历史和 AI Core 会话对不上时自动重建会话并带上此前记录。
- 消息工具栏的「回退到这里」会移除该条消息及后续记录，并将选中问题放回输入框重新编辑。Code 模式下，
  选择项目文件夹后，回退、编辑或重新生成可在 GXTK7 对话框中选择同时回滚已记录的文件改动；
  冲突时保留文件与历史，也可只回退记录。Core 重启后仍能恢复已记录的工具改动。
  无工作区会话只回退记录。旧会话未记录的改动、忽略文件、工作区外文件、后台进程及外部服务不在回滚范围内。
- MCP（stdio）：设置里填服务器 JSON，新会话启动时交给 AI Core 连接。
- 内置 GXDE OS skill：在 Chat 启动时安装到 `~/.gemini/skills/gxde-os/`，指导模型使用本地系统接口。
- `gxde-ai-controller` 独立 deb 包提供受限 CLI 和 stdio MCP：`status`、`wallpaper`、`open-control-center MODULE`、`set-wallpaper PATH`、`--version`；模型可通过 AI Core shell 工具直接调用固定 CLI，或使用 MCP。
  支持读取系统负载、当前壁纸、打开控制中心模块及设置本地壁纸；不执行任意命令或任意 D-Bus 方法。

---

## 🧠 它是怎么工作的

```
用户拖拽
   │
   ├─▶ 合成器检测到 drag 开始 ──▶ 面板淡入
   │
   ├─▶ 拖到「传送门」
   │      └─▶ 合成器进入 portal 模式：窗口缩略图爆炸平铺
   │             └─▶ 光标悬停时把 drag 焦点按缩略图坐标重定向到真实窗口
   │                    └─▶ 松手 = 原生 drop 进目标窗口的输入框
   │
   ├─▶ 拖到「暂存区」 ──▶ 加入列队（文件 / 文字 / 图片）
   │
   └─▶ 拖到「内容工厂」──▶ 按类型展开动作
```

核心是两个决定：

1. **原生 drop，不是粘贴模拟**。合成器在 hover 时把拖拽焦点按缩略图坐标映射到真实窗口，
   目标 App 自己判断落点在哪个输入框，松手是一次真正的 `wl_data_device.drop`。
2. **合成器只负责「画」和「转交」**。小埃同学不读取别人的拖拽数据，也不需要剪贴板。

需要 GXDE 的 Wayland 合成器（flake-wm / gxde-wlcom）配合；其他环境会自动降级为
「窗口图标网格 + 激活目标窗口」的模式，X11 后续支持。

---

## 🧩 组成

| 组件 | 说明 |
| --- | --- |
| `gxde-ai-see` | Qt6 + DTK2 的常驻应用（面板 / 暂存区 / 内容工厂 / 待办 / 聊天） |
| `flake-wm` / `gxde-wlcom` 的 `gxde-portal` 模块 | 拖拽监听、爆炸平铺、原生 drop |
| `gxde-k9` | 开机自启与后台保活：随包安装系统级 `.slimy` 服务，登录后拉起 `gxde-ai-see --daemon`，只有用户退出应用（或取消勾选）时才停 |

---

## 🚧 路线图

| 阶段 | 内容 |
| --- | --- |
| M0 | 技术验证：portal grab + 原生 drop |
| M1 | 应用骨架 + 面板 + 暂存区 |
| M2 | 合成器 portal 模块 + 端到端 |
| M3 | 内容工厂 + 待办 |
| M4 | 小埃同学 Chat |
| M5 | MCP / 压缩 / skill |
| M6 | 打包、k9、i18n、关于 |

---

## 🔨 构建

依赖：Qt 6.8、dtk2widget 6、LayerShellQt 6、ICU、Wayland；对话运行时需要 `gxde-ai-core`。

前端随整包构建。Linux i386 使用已锁定的 Rolldown WASI 构建工具；
`npm run build` 会自动将其 WASM 内存调整为初始 256 MiB、最多 512 MiB，
避开 32 位 Node 的 TypedArray 长度限制。此兼容处理位于
`src/web_ui/scripts/prepare-ia32-wasi.mjs`，只修改安装后的构建工具；
升级 Rolldown 时需同时核对版本和加载器代码，64 位构建保持原设置。

LoongArch/RISC-V 的 Node 20 无法运行 Rolldown WASI 的 SIMD 指令，构建脚本会
自动选用 Vite 7.3.8，并使用 Rollup 和 esbuild 的原生绑定；其他架构继续使用 Vite 8。
两套配置共用资源路径和 Markdown 扩展配置，不改变聊天页面实现。
开发时可用 `GXDE_WEB_UI_COMPAT=1 npm run build` 在其他架构验证兼容路径。
RISC-V 整包构建仍需目标仓库提供 Qt WebEngine；此兼容路径解决的是前端构建工具。

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build          # 安装程序、desktop 与图标
```

打 deb：

```bash
dpkg-buildpackage -b -us -uc
```

## 🚀 使用

```bash
gxde-ai-see --show     # 打开传送门面板
gxde-ai-see --chat     # 打开小埃同学对话
gxde-ai-see --todo     # 打开待办
gxde-ai-see --daemon   # 后台常驻（由 gxde-k9 拉起）
```

- 首次对话：`--chat` → 左下「设置」→「GXDE AI Core 账号」里添加账号（选供应商、填 API Key）。
- 对话输入框左侧「+」：手动选择附件；设置里的「传送门快捷入口」决定拖拽时是否
  自动唤起传送门面板。
- 传送门在 GXDE Wayland 合成器上走爆炸平铺（见 [方案 §4](docs/PLAN.md)）；X11（EWMH）与
  treeland 等支持 `wlr-foreign-toplevel-management` 的合成器上走「最小化 + 窗口网格」；都不支持时自动降级。
- 面板右键菜单：固定位置/大小、恢复默认位置、开机自启与后台保活、清空、关于。
- 安装后 `gxde-k9` 已开启后台保活（`/usr/share/gxde-k9/slimy/gxde-ai-see.slimy`）。
  菜单「退出（停止后台保活）」会写入 `~/.config/GXDE/gxde-ai-see/k9-disabled` 并退出；
  重新勾选「开机自启与后台保活」或重新启动应用即可恢复。

---

## 📄 文档

- [设计方案（v0.2）](docs/PLAN.md)
- 翻译使用与 GXDE Mail 相同的 `translations/translation.conf` 格式，由原生 QTranslator 和 WebView 共用。每条消息按语言后缀填写译文，支持 `ar_sa`、`en_us`、`es_es`、`fr_fr`、`ja_jp`、`ko_kr`、`ru_ru`、`zh_cn`、`zh_hk`，缺失译文回退英语。消息键直接写可读原文，保留 `%1`、`%2` 等参数占位符，换行写为 `\n`、反斜杠写为 `\\`，译文使用双引号包裹的 JSON 字符串。阿拉伯语使用 RTL 布局。

---

## 📜 许可证

GPL-3.0-or-later。见 [LICENSE](LICENSE)。

---

## 🔗 相关

- GXDE OS：<https://gitee.com/GXDE-OS>
- flake-wm：<https://gitee.com/GXDE-OS/gxde-wlcom>
- gxde-k9：<https://gitee.com/GXDE-OS/gxde-k9>

## Persistent memory

AI See builds and installs the original Java memory program in the same required
package. x86-64/ARM64 use Native Image; i386, RISC-V and LoongArch bundle a private
Java runtime. Users do not install a JVM. New chats receive global memories and
Code sessions additionally receive workspace memories, with proactive memory-tool
reminders every turn. The sidebar **Memory** entry opens an embedded GXTK7 panel for
searching, adding, editing and deleting global or workspace memories. Manual
changes refresh existing conversations on their next turn. See [memory setup](docs/memory.md).

## Skills

The main sidebar **技能管理 / Skill Manager** entry opens an embedded right-hand panel
that registers skills from local folders (including a selected
`SKILL.md`), `.skill` packages or Git repository URLs with optional subdirectories. Registration copies the
skill and its resources into Core's standard global directory, or the current
Code workspace when selected. Skills can be enabled, disabled or removed, with
confirmation before removal; the original source is preserved. Duplicate names
are rejected. `.agents/skills` entries can be toggled but remain managed at their
source. Scope toggles do not bypass Core's workspace trust or administrative
policies. Changes reach existing conversations on the next turn without resetting
history or interrupting running work.

Each new conversation receives an initial enabled-skill catalog as turn-scoped
context. Later turns retain a short system prompt reminder to query `list_skills`
and use `activate_skill` to load the relevant workflow. Catalogs do not become
visible messages or stored chat history.

The native integration check `build/gxde-ai-see-skilltest` exercises the embedded
panel against a real Core with an isolated HOME. Set `GXDE_AI_SEE_AICORE` to the
Core executable being tested.

The model-side discovery check is `python3 tests/api/skills.py /path/to/gxde-ai-core`.
It tests initial injection, later tool discovery, live registration, and scope
isolation with a local fake provider and a temporary HOME.

Switching between the Skills/Memory panels and a conversation keeps the conversation
mounted, preserving its scroll position and draft while ongoing work continues.
Registration and removal confirmations remain native GXTK7 dialogs.

### Bundled Wayland computer control Skill

AI See installs `skills/gxde-wayland-computer-control` under
`${prefix}/share/gxde-ai-see/skills` and its native C++ client under
`${prefix}/libexec/gxde-ai-see`. Debian and Arch packages use the same
CMake installation rules. Users do not need a compiler to run the packaged client.
On first Core startup, AI See asks Core for its actual global Skill directory and
registers a symlink before creating conversations. Package upgrades update the
Skill through that link; existing user copies and disabled settings are preserved.
The source remains independently buildable with C++20 and Wayland development tools.

The Skill targets FlakeWM's optional `gxde_ai_input_use_manager_v1` protocol,
not GXDE Wlcom. Availability and local-user authorization are checked at runtime.
Installation never requests an input seat or sends desktop input.
