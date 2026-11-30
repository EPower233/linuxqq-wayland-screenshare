# linuxqq-wayland-screenshare

> **Linux QQ NT (`3.2.36+`) 在 Wayland 下的无感原画屏幕共享补丁**  
> 零后台常驻 · 启动登录零误弹窗 · 首次点击即识别 · 1:1 原画清晰度 · 蓝框自动贴合屏幕边缘 · 全架构跨版本兼容 (`x86_64` / `aarch64`)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform](https://img.shields.io/badge/Wayland-KDE%20%7C%20GNOME%20%7C%20Hyprland%20%7C%20Sway-green.svg)](#快速安装)

---

## 为什么 Wayland 下 Linux QQ 无法正常共享屏幕？

1. **原生 Wayland 下直接被硬编码拦截**：Linux QQ 的音视频通话并不使用 Electron 内置的 PipeWire WebRTC，而是调用 `/opt/QQ/resources/app/avsdk/libAVSDKPlugin.so`。该库在 `IsScreenShareEnvAvailable()` 中检测 `XDG_SESSION_TYPE == "wayland"`，为真时直接报错 `"Screen share on wayland is not yet supported!"`。
2. **切到 XWayland + KDE `xwaylandvideobridge` 也会断流黑屏**：
   - 即使给 QQ 加上 `--ozone-platform=x11`，KDE 自带的 `xwaylandvideobridge` 也仅在 `XCompositeRedirectWindow` 计数大于 0 时维持视频流；
   - 一旦你在 QQ 选窗列表里点完「确定」关闭选窗器，`XComposite` 计数归零，`xwaylandvideobridge` **当场断开 PipeWire 录屏流**，而接管推流的 `broadcast-core.so` 通过 `XShmGetImage` / `XGetImage` 只能读到卡死帧或纯黑画面。
3. **自建普通桥接窗的痛点**：若桥接窗口可见，全屏共享会出现**「无限镜中镜套娃」**；若把桥接窗口缩到 `720p`，不仅共享出去的文字严重发糊，QQ 绘制的 `#0099FF` 蓝色取景框还会悬在屏幕正中间。

---

## 本补丁特性

| 维度 | 表现 |
| :--- | :--- |
| **平时后台占用** | **0 常驻进程**（不共享时完全不启动桥接器，零 CPU / 内存占用） |
| **启动与登录体验** | 通过 `dladdr` 精准排除 `libgdk-3.so.0` 与 `--type=gpu-process`，**打开和登录 QQ 全程静默零弹窗** |
| **发起共享体验** | 通话中点「共享屏幕」→ 系统弹出原生选屏框 → QQ 选窗界面**第一遍**即列出带实时画面的 **「【共享选这个】屏幕共享画面」** |
| **无套娃 & 蓝框贴边** | 桥接画布设为 **`opacity=0.0` 全透明 + 100% 鼠标穿透**（消除镜中镜套娃），且固定对齐 `(0, 0)` 原生分辨率，QQ 的蓝色共享提示框自动贴合整个显示器最外沿 |
| **1:1 原画清晰度** | 最高 `2560×1600` 原生像素直通（`1080p`/`2K` 显示器直接省去 `videoscale` 软件缩放器，字体锐利且更省 CPU） |
| **外部链接 & 冲突修复** | 从 QQ 聊天点击网页链接打开外部浏览器时自动还原原生 Wayland 环境；自动备份修复官方包内置旧版 `libssh2.so.1` 在 Fedora / Arch 下的符号冲突 |
| **跨版本 & 跨架构** | 纯符号与模块归属 (`dladdr`) 识别，**无任何硬编码指令偏移**，同时支持 `x86_64` 与 `aarch64`，升级 QQ 不失效 |

---

## 快速安装

### 1. 确认基础依赖

- **Fedora (KDE / GNOME)**：
  ```bash
  sudo dnf install gcc make python3-gobject python3-cairo gtk3 \
      gstreamer1-plugins-base gstreamer1-plugins-good pipewire-gstreamer
  ```
- **Arch Linux / Manjaro / EndeavourOS**：
  ```bash
  sudo pacman -S --needed gcc make python-gobject python-cairo gtk3 \
      gst-plugins-base gst-plugins-good gst-plugin-pipewire
  ```
- **Ubuntu 24.04+ / Debian 13+**：
  ```bash
  sudo apt install build-essential python3-gi python3-gi-cairo \
      gir1.2-gtk-3.0 gir1.2-gdkx11-3.0 gir1.2-gst-plugins-base-1.0 \
      gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-pipewire gstreamer1.0-x
  ```

### 2. 编译并安装

```bash
git clone https://github.com/EPower233/linuxqq-wayland-screenshare.git
cd linuxqq-wayland-screenshare
./install.sh
```

安装完成后，**彻底退出当前运行的 QQ 并重新打开**。在语音/视频通话中点击「共享屏幕」→ 在系统弹窗中选择显示器或窗口 → 在 QQ 选窗列表中选择 **「【共享选这个】屏幕共享画面」** 即可。

### 3. 一键卸载

```bash
./uninstall.sh
```

---

## 逆向分析与底层原理

关于 Linux QQ 三进程音视频架构、`libAVSDKPlugin.so` 与 `broadcast-core.so` 内部隐藏的半成品 Wayland 分支、`WindowCapturerX11` 唤醒时序以及 `libgdk-3.so.0` 登录期误触发排除原理，详见：

- **[docs/REVERSE_ENGINEERING.md](docs/REVERSE_ENGINEERING.md)**

---

## 配套姊妹项目

- **[wechat-wayland-screenshare](https://github.com/EPower233/wechat-wayland-screenshare)**：微信 Linux 4.x (`xwechat`) Wayland 无感原画屏幕共享补丁（独立命名空间，可与本补丁共存）
- **[wemeet-wayland-fix](https://github.com/EPower233/wemeet-wayland-fix)**：腾讯会议 (WeMeet) Wayland 屏幕共享配置与 Portal 截图权限黑洞修复工具

## License

[MIT License](LICENSE)
