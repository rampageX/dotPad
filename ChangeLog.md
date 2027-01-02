# ChangeLog / 更新记录

## v1.0.1 — Editor context menu / 编辑区右键菜单

- Editor context menu: copy, paste, delete, bold, italic, underline, color and code block / 编辑区右键菜单：复制、粘贴、删除、粗体、斜体、下划线、颜色和代码块
- Optional copy on selection, off by default / 可选选择即复制，默认关闭

## v1.0.0 — Initial stable release / 首个正式版

- Portable native Win32 x64 hierarchical notebook with dark UI / 原生 Win32 x64 单文件便携树形笔记，暗色界面
- Rich text: bold, italic, underline, colors, code blocks and independent font settings / 基础富文本、文字颜色、代码块及独立字体设置
- Full-notebook search, visible highlights and F3 navigation / 全笔记搜索、高亮及 F3 定位
- Optional AES-256-GCM encryption, password retries and idle lock / 可选加密、密码重试及闲置锁定
- Explicit manual saving, atomic replacement, backup, external modification detection and Dropbox save validation / 手动保存、原子替换、备份、外部变更检测及 Dropbox 保存实测
- MemPad plaintext import, TXT/RTF export, portable settings, English/Chinese UI / MemPad 明文导入、TXT/RTF 导出、便携设置及中英双语
- User-accepted preview functionality; no document format changes from the final preview / 已验收的预览版功能；数据库格式不变

## 0.1.0 Preview — text color

- Text color palette, custom color and default color / 文字颜色预设、自定义与恢复默认
- Preserve explicit text colors across RTF reload and code-style changes / 保留已有文字颜色及代码样式切换时的颜色

## 0.1.0 Preview — unlock and font rendering

- Three password attempts with friendly retry and final messages / 三次密码尝试、友好重试及失败提示
- Optional grayscale antialiasing for the RichEdit host font; restart to apply / 可切换灰度抗锯齿，重启生效

## 0.1.0 Preview — explicit saves

- No automatic document writes; page changes stay in memory until explicitly saved / 取消自动保存，切换页面只保留内存修改
- Save, discard or cancel before closing, replacing or manually locking a modified notebook / 退出、切换笔记文件及手动锁定前确认保存
- Idle lock deferred while content is unsaved; tree navigation alone does not trigger save prompts / 未保存时暂缓自动锁定，仅浏览目录不提示保存

## 0.1.0 Preview — menu and save feedback

- Continuous native dropdown switching, no dotted focus outlines / 顶部菜单悬停连续切换、移除虚线焦点边框
- Dirty-content Save accent, confirmation pulse and status / 未保存内容强调、保存成功动画和状态栏反馈
- Dropbox real-world save validation passed (user report) / Dropbox 同步目录保存实测通过（用户反馈）

## 0.1.0 Preview — UI and storage refinement

- Central font settings and existing-page code fonts / 集中字体设置、已有代码段使用当前字体
- Native code paragraph padding and non-persistent search highlighting, F3 next match / 代码段内边距、搜索高亮及 F3 下一个
- Bounded transient file-sharing retries with Win32 diagnostics and tests / 原子保存短暂共享冲突重试、诊断和回归测试

## 0.1.0 Preview

- Initial native Win32 x64 notebook implementation / 原生 Win32 x64 笔记工程初版
- Dark workspace and RichEdit formatting / 暗色工作区及基础富文本
- MemPad 3.x plaintext migration / MemPad 3.x 明文数据迁移
- Versioned file serialization and Windows CNG encryption / 版本化文件及 CNG 加密
- Atomic write, backup, advisory file lock and external-change detection / 原子写入、备份、协作锁及外部修改检测
- Portable preferences and Windows CI / 便携设置及 Windows CI
