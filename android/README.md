# OrreDROID

OrreDROID is the Android port of OrreiOS 0.6. It opens the same launcher pages and phone stylesheet in an Android WebView, with embedded Node Mobile running their backend. Colosseum and XD are separate arm64 libraries from the same game and host code, with SDL2 and the shared Vulkan renderer. Each game runs in a separate Android process and shares the launcher's private saves and settings directory.

The launcher uses Android's file picker to import US revision 0 images. Expect about 1.4 GB of app storage per original image. The app requires Android 13 or later, a 64-bit ARM device and Vulkan 1.1 with dynamic rendering and timeline semaphores. The prebuilt Node Mobile 18.20.4 library has 4 KiB load segments. On a system that cannot load it, the app offers a basic launcher. The game libraries themselves have 16 KiB segment alignment.

## Local build

Use JDK 17 or newer, Python 3.10 or newer, LLVM 19 or newer, Android SDK platform and build tools 35, NDK r28c, CMake and Ninja. Use SDL2 at commit `5d249570393f7a37e037abf22cd6012a4cc56a71` so the native library and the activity sources match. Provide the Khronos `GL/glcorearb.h` and `KHR/khrplatform.h` headers together under one include directory. Orre Launcher's existing Windows build tools have both headers under `msys64/mingw64/include`. Use the Android arm64 library from Node Mobile 18.20.4. Prepare the shared launcher assets with `tools/ios_launcher.py` and install the locked dependencies in its output's `phone` directory, using `ios/launcher/package-lock.json`.

Generate each game's Android objects with `tools/android_objects.py`. Its help lists the input files. Start with either the existing OrreiOS 0.6 generated ARM64 IR or a fresh `COLO_TARGET=android` build using the `game-ir` Ninja target. Keep each game's generated link metadata and IR from the same revision. With the OrreiOS 0.6 Windows worktree, Colosseum uses `build/link-from-launcher` plus `build/syms-from-launcher.ld` and `build/redefine-from-launcher.txt`. XD uses `build/xd-game/from-pc`. Set `COLO_GAME=xd` when generating XD. Use the respective game's linker symbol lists for `--libc` and `--host`.

Configure a fresh CMake build directory with the options below. The Vulkan downloads are pinned in `ext/sms_gx/CMakeLists.txt`. Set `SMS_GX_VULKAN_DEPS` to a folder containing those tarballs for an offline build.

```sh
cmake -S android -B build/android-native -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/ndk/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-33 -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release \
  -DORRE_SDL_SOURCE=/path/to/SDL2 -DORRE_OPENGL_REGISTRY=/path/to/registry/include \
  -DORRE_NODE_LIBRARY=/path/to/arm64-v8a/libnode.so \
  -DORRE_COLOSSEUM_OBJECTS=/path/to/build/android \
  -DORRE_XD_OBJECTS=/path/to/build/xd-game/android
cmake --build build/android-native
python tools/android_apk.py --sdk /path/to/android-sdk --sdl /path/to/SDL2 \
  --node /path/to/arm64-v8a/libnode.so --libcxx /path/to/arm64/libc++_shared.so \
  --launcher-assets /path/to/launcher-app \
  --turnip /path/to/Turnip_v26.0.0_R8.zip \
  --native build/android-native --out build/OrreDROID.apk
```

`--turnip` takes the graphics driver offered on Adreno devices, from [K11MCH1's release v26.0.0-rc08](https://github.com/K11MCH1/AdrenoToolsDrivers/releases/tag/v26.0.0-rc08) (the script checks it is that file). Leave it out to build an app without it.

The packaging script verifies the signature and alignment. Keep `build/android-package/orredroid-development.p12` for local updates, since Android uses the same signing key to recognize an update. Build and install locally using your own discs.

## Device test

Install the APK on an ARM64 Android device. Import each disc, start each game, reach its title screen and load or start a save. Exercise touch editing, rotation, background and resume, audio, and closing the game back to the launcher. Use **Export game log** after a launch failure. Android's `adb logcat` also shows startup and library-loading errors that can happen before the game opens its log.
