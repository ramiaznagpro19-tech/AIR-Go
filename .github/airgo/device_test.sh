#!/bin/bash
# Usage: device_test.sh <apk> <package> <label>
APK="$1"; PKG="$2"; LABEL="$3"
OUT="device_out/$LABEL"; mkdir -p "$OUT"
set -x
adb wait-for-device
adb shell getprop ro.product.cpu.abilist
adb shell getprop ro.build.version.sdk
adb install -r -g "$APK" || adb install -r -g --abi arm64-v8a "$APK" || { echo "INSTALL FAILED"; exit 0; }
adb shell appops set "$PKG" MANAGE_EXTERNAL_STORAGE allow
adb shell appops set "$PKG" android:manage_external_storage allow
adb shell settings put global window_animation_scale 0

shot() { adb exec-out screencap -p > "$OUT/$1.png"; }
dump() { adb logcat -d > "$OUT/$1_logcat.txt"; echo "===== [$LABEL] $1 (filtered logcat) ====="; grep -a -i -E "godot|airgo|AndroidRuntime|FATAL|SIGSEGV|SIGABRT|libc  |DEBUG   |crash|backtrace|#[0-9]{2} pc|Unable|ERROR|Vulkan|OpenGL" "$OUT/$1_logcat.txt" | grep -v -E "chatty|gralloc" | tail -250; }

for R in gl_compatibility mobile; do
  D=/sdcard/Documents/airgo_$R
  adb shell rm -rf "$D"; adb shell mkdir -p "$D"
  rm -rf /tmp/tp && cp -r .github/airgo/testproj /tmp/tp && sed -i "s/RENDERER/$R/" /tmp/tp/project.godot
  adb push /tmp/tp/. "$D/" >/dev/null

  # 2) Editor opened on the project, then Play (F5) like the user does.
  adb shell am force-stop "$PKG"; adb logcat -c
  adb shell am start -W -n "$PKG/org.godotengine.editor.ProjectManager" --esa command_line_params "--path,$D,--editor"
  sleep 60; shot "editor_60s_$R"; sleep 120; shot "editor_$R"; dump "editor_open_$R"
  sleep 60; shot "editor_play_$R"; dump "editor_play_$R"
  adb shell pidof "$PKG" && echo "[$LABEL] editor_$R: EDITOR ALIVE" || echo "[$LABEL] editor_$R: EDITOR NOT RUNNING"
  adb shell pidof "$PKG:GodotGame" && echo "[$LABEL] editor_play_$R: GAME PROCESS ALIVE" || echo "[$LABEL] editor_play_$R: GAME PROCESS NOT RUNNING"
  adb shell pidof "$PKG:EmbeddedGodotGame" && echo "[$LABEL] editor_play_$R: EMBEDDED GAME ALIVE"
  grep -a -h -E "AIRGO_(GAME|AUTOPLAY)" "$OUT"/*_logcat.txt | sort | uniq -c
done
adb shell am force-stop "$PKG"
exit 0
