#!/usr/bin/env bash
# Wayland Screen-Share Wrapper for Linux QQ NT (3.2+)

export ORIG_WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-}"
export ORIG_XDG_SESSION_TYPE="${XDG_SESSION_TYPE:-}"
export ORIG_XDG_CURRENT_DESKTOP="${XDG_CURRENT_DESKTOP:-}"

unset WAYLAND_DISPLAY
export XDG_SESSION_TYPE=x11
export GTK_IM_MODULE="${GTK_IM_MODULE:-fcitx}"

HOOK_SO="@HOOK_SO_PATH@"
if [ -f "$HOOK_SO" ]; then
    export LD_PRELOAD="${HOOK_SO}${LD_PRELOAD:+:$LD_PRELOAD}"
fi

exec "@QQ_REAL_BIN@" --ozone-platform=x11 "$@"
