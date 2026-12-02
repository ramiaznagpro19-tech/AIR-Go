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

  # Game mode: the same engine startup as when Play is pressed (project run without --editor).
  for MODE in plain debug; do
    ARGS="--path,$D"
    [ "$MODE" = debug ] && ARGS="--path,$D,--remote-debug,tcp://127.0.0.1:6007,--editor-pid,1,--debug-collisions"
    adb shell am force-stop "$PKG"; adb logcat -c
    adb shell am start -W -n "$PKG/org.godotengine.editor.ProjectManager" --esa command_line_params "$ARGS"
    sleep 50; shot "game_${MODE}_$R"; dump "game_${MODE}_$R"
    if grep -a -q "AIRGO_GAME_STARTED_OK" "$OUT/game_${MODE}_${R}_logcat.txt"; then echo "[$LABEL] game_${MODE}_$R: GAME STARTED OK"; else echo "[$LABEL] game_${MODE}_$R: GAME DID NOT START"; fi
    grep -a -E "Unable to set up|F DEBUG|Abort message|FATAL EXCEPTION|E godot   : ERROR" "$OUT/game_${MODE}_${R}_logcat.txt" | grep -v -E "SceneShaderGLES3|_compile_specialization|Method/function failed" | head -15
  done
  grep -a -h -E "AIRGO_(GAME|AUTOPLAY)" "$OUT"/*_logcat.txt | sort | uniq -c
done
adb shell am force-stop "$PKG"
exit 0
