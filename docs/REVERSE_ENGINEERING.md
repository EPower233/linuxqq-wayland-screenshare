# Linux QQ NT (`3.2.36+`) 屏幕共享逆向分析报告

本文档详细记录了对 Linux QQ (`/opt/QQ/qq`、`libAVSDKPlugin.so`、`broadcast-core.so`、`major.node`) 屏幕共享架构的逆向结论与补丁设计原理。

---

## 1. 三进程音视频架构分工

Linux QQ 发起通话屏幕共享时，工作流横跨三个进程：
1. **Electron Browser 主进程 (`/opt/QQ/qq`)**：负责选窗界面底层源枚举，调用 Chromium WebRTC 的 `WindowCapturerX11` (`XCompositeQueryExtension` -> `GetWindowList` -> `XCompositeRedirectWindow`)。
2. **Electron Renderer 渲染进程**：运行 `major.node`，渲染选窗弹窗，并在共享期间根据目标窗口几何尺寸绘制 `#0099FF` 蓝色提示框。
3. **PPAPI 插件进程 (`/opt/QQ/qq --type=ppapi --no-sandbox`)**：加载 `/opt/QQ/resources/app/avsdk/libAVSDKPlugin.so` 与同目录的 `broadcast-core.so`，执行环境检查、X11 抓帧与 H.264 硬件/软件编码。

---

## 2. `libAVSDKPlugin.so` 与 `broadcast-core.so` 内部的隐藏发现

反汇编 `broadcast-core.so` 与 `libAVSDKPlugin.so` 揭示了一个非常耐人寻味的细节：

- **底层 `broadcast-core.so` 其实已包含 Wayland 代码**：存在 `CreateCaptureSelector` 与 `MonitorCapture_WaylandProc`，内部通过 `DllGetFuncByName` 动态加载 PipeWire 并请求 `org.freedesktop.portal.ScreenCast`。
- **上层 `libAVSDKPlugin.so` 却硬编码封死了 Wayland**：
  `util::IsWayland()` 读取 `getenv("XDG_SESSION_TYPE")` 并与 `"wayland"` 比较，以下两个核心门禁函数直接拦截了共享：
  1. `QRTCServiceInterfaceWrapper::IsScreenShareEnvAvailable(unsigned int)`：执行 `return !util::IsWayland();`；
  2. `QRTCServiceInterfaceWrapper::OnCheckScreenShareAvailableRsp(...)`：当 `util::IsWayland()` 返回 `true` 时，强制覆写返回码并输出错误 `"Screen share on wayland is not yet supported!"`。
- 而在 X11 分支下，前端将选中的 X11 窗口 XID 传给 `QRTCServiceInterfaceWrapper::SetScreenCaptureWindowInfo(uint32_t, bool is_full_screen, unsigned long window_id, bool share_audio)`，最终由 `broadcast-core.so` 的 `MonitorCapture_X11Proc` 通过 `XShmCreateImage` + `XShmGetImage`（及 `XGetImage` 回退）高速抓帧。

这也直接解释了**为什么 KDE 自带的 `xwaylandvideobridge` 在 QQ 上必然失败**：
- `xwaylandvideobridge` 只有在窗口被 `XCompositeRedirectWindow` 重定向时才开启 PipeWire 流；
- QQ 的选窗面板关闭后，Electron 释放 `XComposite` 重定向，`MonitorCapture_X11Proc` 接手后只调用 `XShmGetImage` 而不调用 `XCompositeRedirectWindow`，导致 `xwaylandvideobridge` 误以为无人使用而立即断流！

---

## 3. 精准按需唤醒与消除登录误弹窗

```mermaid
sequenceDiagram
    participant User as 用户操作
    participant GDK as 登录期 libgdk-3 / gpu-process
    participant PPAPI as PPAPI (libAVSDKPlugin.so)
    participant Browser as Browser 主进程 (WindowCapturerX11)
    participant Hook as libqq_share_hook.so
    participant Bridge as qq-share-bridge

    User->>GDK: 1. 启动并登录 QQ
    GDK->>Hook: XCompositeQueryExtension()
    Note over Hook: dladdr 显示调用方为 libgdk-3.so.0 (非 /qq)，直接静默放行！
    User->>PPAPI: 2. 通话中点击「共享屏幕」-> IsScreenShareEnvAvailable()
    PPAPI->>Hook: getenv("XDG_SESSION_TYPE") (dladdr 匹配 libAVSDKPlugin.so)
    Hook-->>PPAPI: 返回 "x11"
    User->>Browser: 3. 打开选窗器 -> 构造 WindowCapturerX11
    Browser->>Hook: XCompositeQueryExtension() (dladdr 确认为 /qq 主程序!)
    Hook->>Bridge: 在 GetWindowList() 之前拉起桥接器并等待首帧写入完成
    Bridge-->>Hook: state = "streaming"
    Browser->>User: 4. 首次枚举即显示带实时缩略图的「【共享选这个】屏幕共享画面」
    loop 推流期 (MonitorCapture_X11Proc)
        PPAPI->>Hook: XShmGetImage / XGetImage
        Hook->>Bridge: 每秒刷新 .active 心跳文件
    end
```

这里解决了两个极其隐蔽的工程陷阱：
1. **为什么必须拦截 `XCompositeQueryExtension` 而不是 `XCompositeRedirectWindow`？**  
   在 `WindowCapturerX11` 中，`GetSourceList()` 先调用 `GetWindowList()` (`XQueryTree`) 获取当前窗口列表，随后才对已在列表中的窗口调用 `SelectSource()` -> `XCompositeRedirectWindow`。若等到 `XCompositeRedirectWindow` 才唤醒桥接器，第一遍 `GetWindowList()` 时桥接窗口尚未创建（甚至当桌面无其他 X11 窗口时根本不会进入 `SelectSource`）。而 `XCompositeQueryExtension` 位于 `WindowCapturerX11` 构造函数中，严格早于 `GetWindowList()`。
2. **为什么刚登录 QQ 时会误弹一次系统选屏框？如何跨版本根治？**  
   排查重定位表与调用栈发现：整个 180MB 的 `/opt/QQ/qq` 二进制内部**只有 `WindowCapturerX11` 构造函数一处**调用了 `XCompositeQueryExtension`；登录期的调用全部来自 `--type=gpu-process` 子进程以及主进程加载的 `/usr/lib64/libgdk-3.so.0`（初始化 GTK3 透明视觉与输入法时调用）。  
   因此，只需限定主进程（`/proc/self/cmdline` 不含 `--type=`）并通过 `dladdr(__builtin_return_address(0), &info)` 校验 `info.dli_fname` 以 `"/qq"` 结尾，即可在不依赖任何硬编码地址偏移的前提下实现 **0 误触发、100% 跨版本与跨架构 (`x86_64` / `aarch64`) 兼容**。

---

## 4. 1:1 原画直通与 `#0099FF` 蓝色共享框贴边对齐

- **消除 720p 模糊**：当源画面分辨率不超过 `2560×1600`（如常见的 `1920×1080` 或 `2560×1440` 显示器）时，`qq-share-bridge` 直接构建 `pipewiresrc -> capsfilter(video/x-raw) -> videoconvert -> ximagesink` 管线，**完全跳过软件 `videoscale` 缩放器**，实现 1:1 像素级原画直通。
- **消除桌面套娃与蓝框悬空**：
  - 画布窗口设置 `set_opacity(0.0)` + `set_decorated(False)` + 空 `XShape` 输入区域 (`cairo.Region()`)，在 Wayland 桌面与录屏流中完全不可见且鼠标 100% 穿透，同时 XWayland 的重定向后台 Pixmap 仍完整保存 RGB 图像供 `XShmGetImage` 抓取；
  - 画布固定在 `(0, 0)` 并匹配屏幕原生尺寸，使 QQ `StartDrawingWindowCapture` / `major.node` 绘制的 `#0099FF` 蓝色取景框自然贴合在屏幕最外沿，不再横在窗口中央。

---

## 5. 官方包内置 `libssh2.so.1` 符号冲突说明

Linux QQ 官方 RPM/DEB 包在 `/opt/QQ/resources/app/libssh2.so.1` 与 `/opt/QQ/resources/app/avsdk/bugly/libssh2.so.1` 附带了旧版 `libssh2`。在 Fedora / Arch 等使用新版 `libcurl` / `gvfs` 的系统上，进程内加载旧版 `libssh2.so.1` 会导致调用系统文件对话框或网络组件时发生符号版本冲突崩溃。`install.sh` 会自动检测系统 `libssh2.so.1` 并将冲突副本安全备份为 `.bak`。
