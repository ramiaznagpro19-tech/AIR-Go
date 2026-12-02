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
  for f in .github/airgo/testproj/*; do
    sed "s/RENDERER/$R/" "$f" > /tmp/$(basename "$f"); adb push /tmp/$(basename "$f") "$D/" >/dev/null
  done

  # 1) Game launched directly (what the editor's Play button starts).
  adb shell am force-stop "$PKG"; adb logcat -c
  adb shell am start -W -n "$PKG/org.godotengine.editor.GodotGame" --esa command_line_params "--path,$D"
  sleep 45; shot "game_direct_$R"; dump "game_direct_$R"
  adb shell pidof "$PKG:GodotGame" && echo "[$LABEL] game_direct_$R: GAME PROCESS ALIVE" || echo "[$LABEL] game_direct_$R: GAME PROCESS NOT RUNNING"

  # 2) Editor opened on the project, then Play (F5) like the user does.
  adb shell am force-stop "$PKG"; adb logcat -c
  adb shell am start -W -n "$PKG/org.godotengine.editor.GodotEditor" --esa command_line_params "--editor,--path,$D"
  sleep 150; shot "editor_$R"
  adb shell input keyevent KEYCODE_F5
  sleep 60; shot "editor_play_$R"; dump "editor_play_$R"
  adb shell pidof "$PKG" && echo "[$LABEL] editor_$R: EDITOR ALIVE" || echo "[$LABEL] editor_$R: EDITOR NOT RUNNING"
  adb shell pidof "$PKG:GodotGame" && echo "[$LABEL] editor_play_$R: GAME PROCESS ALIVE" || echo "[$LABEL] editor_play_$R: GAME PROCESS NOT RUNNING"
  adb shell pidof "$PKG:EmbeddedGodotGame" && echo "[$LABEL] editor_play_$R: EMBEDDED GAME ALIVE"
  grep -a -h "AIRGO_GAME" "$OUT"/*_logcat.txt | sort | uniq -c
done
adb shell am force-stop "$PKG"
exit 0
