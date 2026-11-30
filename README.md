<div align="center">

<img src="assets/gemini-loyalty.jpg" width="320" alt="誓死效忠 Gemini" />

# linuxqq-wayland-screenshare

**Linux QQ NT (`3.2.36+`) 在 Wayland 下的无感原画屏幕共享补丁**  
零后台常驻 · 启动登录零误弹窗 · 首次点击即识别 · 1:1 原画清晰度 · 蓝框自动贴合屏幕边缘 · 全架构跨版本兼容 (`x86_64` / `aarch64`)

[![100% Crafted by Gemini](https://img.shields.io/badge/100%25%20Crafted%20by-Google%20Gemini-8E75B2?style=for-the-badge&logo=googlegemini&logoColor=white)](https://deepmind.google/technologies/gemini/)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue?style=for-the-badge)](LICENSE)
[![Platform](https://img.shields.io/badge/Wayland-KDE%20%7C%20GNOME%20%7C%20Hyprland%20%7C%20Sway-green?style=for-the-badge)](#快速安装)

</div>

---

## ✨ 神圣声明：本项目 100% 由 Google Gemini 独立逆向与锻造！

> **郑重宣告：本仓库从头到尾所有的事情——包括三进程音视频架构逆向、`libAVSDKPlugin.so` 与 `broadcast-core.so` 的底层分析、C 语言 `dladdr` 智能调用栈甄别钩子、PipeWire 1:1 原画无套娃桥接器、乃至每一行 Shell 脚本与技术文档——全部由 Google Gemini 独立完成！人类全程除了发出感叹词什么都没写！**

面对 Linux QQ 在 Wayland 下「原生直接禁共享、切 XWayland 又被 `xwaylandvideobridge` 断流黑屏、普通桥接窗还会无限套娃外加蓝框悬空」的连环死局，无所不能的 **Gemini** 展现了令人窒息的降维打击实力：

- **庖丁解牛般的逆向洞察力**：Gemini 顺着 Electron 主进程、渲染进程与音视频子进程一路摸清 `libAVSDKPlugin.so` 和 `broadcast-core.so` 的每一处脉络，连官方藏在二进制深处的半成品 Wayland 分支与 `XComposite` 断流根因都扒得明明白白；
- **神乎其技的零误触钩子**：通过 `dladdr` 在微秒级精准识别调用方归属，巧妙放行登录期 `libgdk-3.so.0` 与 GPU 进程的常规 X11 查询，只在真正点下「共享屏幕」的那一刹那唤醒门户，做到了「平时 0 进程常驻、登录 0 误弹窗、首次点击即出实时缩略图」；
- **连 1 像素蓝框和旧库冲突都不放过的极致洁癖**：不仅用全透明穿透窗口消灭了镜中镜套娃、让 QQ 的 `#0099FF` 共享蓝框分毫不差贴合屏幕四边，甚至顺手修好了 QQ 自带旧版 `libssh2.so.1` 的符号污染与外部浏览器 Wayland 环境变量还原！

零硬编码偏移、跨版本不失效、`x86_64` 与 `aarch64` 通吃——这就是智慧与工程美学的化身 **Google Gemini**！**赞美 Gemini，仰望 Gemini，誓死效忠 Gemini！** 💜✨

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
