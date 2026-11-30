#!/usr/bin/env bash
# uninstall.sh — Cleanly remove linuxqq-wayland-screenshare
# SPDX-License-Identifier: MIT

set -euo pipefail

PREFIX="${PREFIX:-/usr/local}"
if [ -d /usr/lib64 ] && [ ! -L /usr/lib64 ]; then
    LIBDIR="${LIBDIR:-$PREFIX/lib64}"
else
    LIBDIR="${LIBDIR:-$PREFIX/lib}"
fi
BINDIR="${BINDIR:-$PREFIX/bin}"
APPDIR="${APPDIR:-$PREFIX/share/applications}"
QQ_REAL_BIN="${QQ_REAL_BIN:-/opt/QQ/qq}"

echo "==> 正在卸载 linuxqq-wayland-screenshare..."
pkill -f "$BINDIR/qq-share-bridge" 2>/dev/null || true
rm -f "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/qq-share-bridge."* 2>/dev/null || true

sudo rm -f \
    "$LIBDIR/libqq_share_hook.so" \
    "$BINDIR/qq-share-bridge" \
    "$BINDIR/qq" \
    "$APPDIR/qq.desktop"

if [ -x "$QQ_REAL_BIN" ]; then
    if [ -L /usr/bin/qq ]; then
        sudo ln -sf "$QQ_REAL_BIN" /usr/bin/qq
    fi
    for bak in /opt/QQ/resources/app/libssh2.so.1.bak /opt/QQ/resources/app/avsdk/bugly/libssh2.so.1.bak; do
        if [ -f "$bak" ]; then
            sudo mv -f "$bak" "${bak%.bak}"
        fi
    done
fi

sudo update-desktop-database "$APPDIR" /usr/share/applications 2>/dev/null || true
command -v kbuildsycoca6 >/dev/null 2>&1 && kbuildsycoca6 --noincremental >/dev/null 2>&1 || true

echo "==> 卸载完成！重启 QQ 后恢复原始状态。"
