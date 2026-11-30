#!/usr/bin/env bash
# install.sh — Installer for linuxqq-wayland-screenshare
# SPDX-License-Identifier: MIT

set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="${PREFIX:-/usr/local}"
if [ -d /usr/lib64 ] && [ ! -L /usr/lib64 ]; then
    LIBDIR="${LIBDIR:-$PREFIX/lib64}"
else
    LIBDIR="${LIBDIR:-$PREFIX/lib}"
fi
BINDIR="${BINDIR:-$PREFIX/bin}"
APPDIR="${APPDIR:-$PREFIX/share/applications}"

QQ_REAL_BIN="${QQ_REAL_BIN:-/opt/QQ/qq}"
HOOK_SO_PATH="$LIBDIR/libqq_share_hook.so"
BRIDGE_BIN_PATH="$BINDIR/qq-share-bridge"

echo "================================================================"
echo "  Linux QQ NT Wayland 无感原画屏幕共享补丁 — 安装程序"
echo "================================================================"

missing=()
command -v gcc >/dev/null 2>&1 || missing+=("gcc")
command -v python3 >/dev/null 2>&1 || missing+=("python3")

python3 - << 'PY' 2>/dev/null || missing+=("python3-gobject / gtk3 / gstreamer1-pipewire")
import cairo, gi
gi.require_version("Gtk", "3.0")
gi.require_version("GdkX11", "3.0")
gi.require_version("Gst", "1.0")
gi.require_version("GstVideo", "1.0")
from gi.repository import Gtk, GdkX11, Gst, GstVideo
Gst.init(None)
assert Gst.ElementFactory.find("pipewiresrc") is not None
assert Gst.ElementFactory.find("ximagesink") is not None
PY

if [ "${#missing[@]}" -gt 0 ]; then
    echo "[错误] 缺少以下本地运行或编译依赖："
    for m in "${missing[@]}"; do echo "  - $m"; done
    echo ""
    echo "  Fedora:        sudo dnf install gcc make python3-gobject python3-cairo gtk3 gstreamer1-plugins-base gstreamer1-plugins-good pipewire-gstreamer"
    echo "  Arch Linux:    sudo pacman -S --needed gcc make python-gobject python-cairo gtk3 gst-plugins-base gst-plugins-good gst-plugin-pipewire"
    echo "  Ubuntu/Debian: sudo apt install build-essential python3-gi python3-gi-cairo gir1.2-gtk-3.0 gir1.2-gdkx11-3.0 gir1.2-gst-plugins-base-1.0 gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-pipewire gstreamer1.0-x"
    exit 1
fi

echo "==> [1/4] 编译 QQ 跨版本自适应钩子库 (libqq_share_hook.so)..."
make -C "$REPO_DIR" PREFIX="$PREFIX" LIBDIR="$LIBDIR" BINDIR="$BINDIR" all

echo "==> [2/4] 安装组件到 $PREFIX (需要 sudo 权限)..."
TMP_STAGE="$(mktemp -d)"
trap 'rm -rf "$TMP_STAGE"' EXIT

sed -e "s|@HOOK_SO_PATH@|$HOOK_SO_PATH|g" \
    -e "s|@QQ_REAL_BIN@|$QQ_REAL_BIN|g" \
    "$REPO_DIR/wrappers/qq.sh" > "$TMP_STAGE/qq"

sudo mkdir -p "$LIBDIR" "$BINDIR" "$APPDIR"
sudo install -m 0755 "$REPO_DIR/build/libqq_share_hook.so" "$HOOK_SO_PATH"
sudo install -m 0755 "$REPO_DIR/src/qq-share-bridge" "$BRIDGE_BIN_PATH"
sudo install -m 0755 "$TMP_STAGE/qq" "$BINDIR/qq"

if [ -x "$QQ_REAL_BIN" ]; then
    # Resolve bundled libssh2.so.1 ABI clash with system libcurl/gvfs on Fedora & Arch
    if ldconfig -p 2>/dev/null | grep -q 'libssh2\.so\.1'; then
        for bundled_ssh in /opt/QQ/resources/app/libssh2.so.1 /opt/QQ/resources/app/avsdk/bugly/libssh2.so.1; do
            if [ -f "$bundled_ssh" ]; then
                echo "    备份冲突旧库: $bundled_ssh -> ${bundled_ssh}.bak"
                sudo mv -f "$bundled_ssh" "${bundled_ssh}.bak"
            fi
        done
    fi
    if [ -L /usr/bin/qq ] && [ "$(readlink -f /usr/bin/qq 2>/dev/null || true)" = "$QQ_REAL_BIN" ]; then
        sudo ln -sf "$BINDIR/qq" /usr/bin/qq
    fi
    if [ -f /usr/share/applications/qq.desktop ]; then
        sed "s|^Exec=.*|Exec=$BINDIR/qq %U|" /usr/share/applications/qq.desktop > "$TMP_STAGE/qq.desktop"
        sudo install -m 0644 "$TMP_STAGE/qq.desktop" "$APPDIR/qq.desktop"
    fi
fi

if command -v restorecon >/dev/null 2>&1; then
    sudo restorecon -R "$HOOK_SO_PATH" "$BRIDGE_BIN_PATH" "$BINDIR/qq" "$APPDIR" 2>/dev/null || true
fi

echo "==> [3/4] 停用与 QQ XGetImage 冲突的 xwaylandvideobridge..."
if [ -f /etc/xdg/autostart/org.kde.xwaylandvideobridge.desktop ] || command -v xwaylandvideobridge >/dev/null 2>&1; then
    AUTOSTART_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/autostart"
    mkdir -p "$AUTOSTART_DIR"
    cat > "$AUTOSTART_DIR/org.kde.xwaylandvideobridge.desktop" << 'EOF'
[Desktop Entry]
Type=Application
Name=Xwayland Video Bridge (Disabled)
Exec=xwaylandvideobridge
Hidden=true
EOF
    pkill -x xwaylandvideobridge 2>/dev/null || true
fi

echo "==> [4/4] 刷新桌面启动器缓存..."
sudo update-desktop-database "$APPDIR" /usr/share/applications 2>/dev/null || true
command -v kbuildsycoca6 >/dev/null 2>&1 && kbuildsycoca6 --noincremental >/dev/null 2>&1 || true

echo ""
echo "安装完成！请从系统托盘彻底退出【QQ】并重新打开即可生效。"
