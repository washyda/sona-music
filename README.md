# Sona Music (Navidrome & OpenSubsonic Client)

一个使用 **C++20 + Qt 6 Quick (QML)** 编写的跨平台桌面音乐播放器，UI 对照 [qier222/YesPlayMusic](https://github.com/qier222/YesPlayMusic) 新版视觉体系设计并直接对接 **Navidrome / OpenSubsonic** API。

## 特性与设计取舍

### 保留与还原
- **双模式唱片架（Record Shelf）**：支持站立书脊唱片架视图（鼠标悬停抽出预览与快捷播放）与专辑封面网格视图切换，支持曲库排序、曲库歌曲分页滚动加载、艺术家气泡墙与歌单网格。
- **3D Coverflow**：支持鼠标拖拽、滚轮及键盘左右键切换的透视封面流浏览。
- **动态封面取色与 6 套预设强调色**：基于当前播放封面异步提取主辅色生成沉浸式背景流光，并内置 `Lilac / Sky / Mint / Sun / Rose / Flame` 强调色与深/浅/跟随系统外观。
- **一体化 Now Playing 页面**：同步歌词（支持翻译双行、距离透明度衰减、悬停高亮、点击跳转与间奏提示）、实时播放队列、相似推荐同屏切换。
- **完整 Navidrome 对接**：OpenSubsonic 随机加盐 MD5 认证、Raw 无损/MP3 转码与码率上限切换、`scrobble` 上报、专辑/歌曲/艺术家收藏与防阻塞封面异步磁盘缓存。

### 刻意做减法的模块
- 移除 JS 插件沙箱与在线扩展市场（由 Navidrome 单一曲库源直连替代）。
- 移除歌曲评论区与本地磁盘目录扫描器（Navidrome API 不提供歌曲评论，曲库索引由 Navidrome 服务端统一维护）。

## 构建依赖（Fedora 45 示例）

需要 Qt 6.5+ 开发头文件与构建工具：

```bash
sudo dnf install -y \
  cmake ninja-build gcc-c++ \
  qt6-qtbase-devel \
  qt6-qtdeclarative-devel \
  qt6-qtmultimedia-devel \
  qt6-qtsvg-devel \
  qt6-qtshadertools-devel
```

## 编译与运行

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/sona-music
```
