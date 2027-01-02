# dotPad

Lightweight portable hierarchical notebook for Windows 10/11 x64, using native Win32 and the system RichEdit control. An independent implementation, not a modification of MemPad or its executable.

**[Download dotPad v1.0.1 (Windows x64)](https://github.com/rampageX/dotPad/releases/latest)** — portable single EXE, no installation or third-party runtime required.

## Features

- Dark native workspace with adjustable tree/editor splitter, page title, breadcrumb, quick search and formatting toolbar.
- Unicode hierarchy: new page/child, rename, delete subtree, move, indent, drag-to-reparent and expansion state.
- Bold, italic, underline, text color (presets/custom/default) and paragraph-oriented code style, with independent body/code font settings. Font preferences apply when existing pages are opened, preserving bold/italic/underline and custom text colors.
- Single-file .dpad storage; optional authenticated AES-256-GCM, PBKDF2-HMAC-SHA256 (600,000 iterations), random 128-bit salt and fresh random 96-bit nonce per save. Windows CNG only.
- Manual save only (Ctrl+S or Save); switching pages keeps edits in memory. Closing, replacing or manually locking a modified notebook asks whether to save. Five-minute idle lock is deferred while content has unsaved changes. Atomic replacement, previous complete .bak, advisory sidecar lock and external-change hash check.
- Read-only import of plaintext MemPad 3.x (.lst/.help), UTF-8 and selectable ANSI code pages. Preserves order, hierarchy, title, body and background metadata (not applied to dark palette).
- Editor context menu with copy/paste/delete, text formatting and optional copy on selection (off by default). Clipboard content may be visible to other applications or clipboard history.
- Current-page UTF-8 TXT / RTF export; warning before unencrypted export of a private page.
- English/Chinese UI, basic high DPI, portable INI preferences including window position, font and last notebook path.

## Build

Install Visual Studio 2022 with Desktop development with C++ and CMake, then run build.cmd. The output is build/Release/dotPad.exe. The Windows CI workflow builds x64 and tests the model, native RichEdit editor and CNG storage. Static MSVC runtime, Windows system libraries only.

## Safety and limitations

- Encrypted MemPad files must first be decrypted and saved separately in the original application. The original is never modified.
- Encrypt/change password creates a NEW encrypted file. Original plaintext and backups remain; handle those separately.
- Encryption protects stored content, not a compromised PC, clipboard, screenshots, memory dumps or OS paging. Memory clearing is best effort. Filename and last-open path are not encrypted. External-change checks are not a merge/sync engine.
- Up to three password attempts per open/unlock; authentication failure leaves the file unchanged. Grayscale antialiasing is a RichEdit host-font request (on by default, toggle in Settings and restart); the control may override it. No password recovery. Keep known-good backups. The encryption and storage implementation has not been independently audited; this is not a dedicated password manager.
- Standard file/font dialogs and native scrollbars depend on Windows theme. Styling, IME, DPI, startup and editor behavior require interactive Windows acceptance.
- Global search highlights visible matches; Enter/F3 advances through titles and individual body matches. Highlighting is not saved. No Markdown export, syntax highlighting, rich clipboard paste or multi-generation backup history in v1.0.1.

---

# dotPad（中文）

原生 Win32 / C++20 树形笔记软件，面向 Windows 10/11 x64，使用系统 RichEdit。独立开发，不修改或分发 MemPad 原程序。

**[下载 dotPad v1.0.1（Windows x64）](https://github.com/rampageX/dotPad/releases/latest)** — 单 EXE 便携版，无需安装及第三方运行库。

## 功能

- 暗色原生界面、分隔条、目录树、页面标题、面包屑、搜索及格式工具栏；搜索匹配高亮、Enter/F3 循环定位。
- Unicode 多级目录：新建同级/子页面、重命名、删除子树、上下移动、升降级、拖拽到目标节点下。
- 加粗、斜体、下划线、文字颜色（预设、自定义、恢复默认）、段落式代码样式；正文与代码字体独立设置，已有页面也应用当前字体偏好，保留粗体、斜体、下划线和自定义文字颜色。
- 单文件 AES-256-GCM 可选认证加密；PBKDF2-HMAC-SHA256（600,000 次），随机盐，每次保存使用全新随机 nonce。
- 仅手动保存（Ctrl+S 或保存按钮）；切换页面保留内存中的修改。退出、切换笔记文件或手动锁定前确认是否保存。五分钟闲置锁定仅在没有未保存内容时执行。原子替换（短暂共享冲突有限重试）、上一个完整版本备份、外部文件变更检查及同程序写入锁。
- 导入未加密 MemPad 3.x，保留层级、顺序、标题、正文、旧背景色元数据（暗色界面不应用原背景色）；UTF-8 和可选 ANSI 代码页。
- 编辑区右键菜单：复制、粘贴、删除及文字格式；可选选择即复制（默认关闭，剪贴板内容可能被其他程序或剪贴板历史读取）。
- 当前页 TXT / RTF 导出。中英双语、基础高 DPI 支持、便携 INI 记忆窗口位置大小及字体；集中设置菜单、工具栏、树型列表、正文和代码字体。

构建：安装 VS 2022 C++ 桌面开发和 CMake 后运行 build.cmd，产物位于 build/Release/dotPad.exe。也可通过 Windows CI 获取测试构建。

## 注意事项

打开或解锁加密笔记时最多尝试三次密码；失败不修改原文件。设置中的灰度抗锯齿默认开启，切换后重启生效（RichEdit 可能覆盖渲染请求，实际效果需实机确认）。

旧加密 .lst 需先用 MemPad 解密另存；dotPad 不写入旧数据。加密另存生成新文件，保留原有文件和备份，需自行妥善处理。加密保护文件内容而非操作系统内存、剪贴板、截图或受控电脑。文件名、最近打开路径未加密。加密及存储实现尚未经过独立审计，不作为专用密码管理器。

v1.0.1 暂不实现 Markdown 导出、语法高亮、富文本粘贴、全局结果列表、多代备份或合并同步。系统文件和字体选择器外观取决于系统。
