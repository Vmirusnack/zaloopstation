# Loop Engine for Android: libloopengine.so, loaded by the app's LoopEngine plugin (JNI) and playing through AAudio.
# Built by .github/workflows/build-app.yml with the Android NDK:
#   cmake -S engine/android -B build-android -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26
cmake_minimum_required(VERSION 3.22)
project(LoopEngineAndroid CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(loopengine SHARED loopengine_android.cpp)
target_compile_options(loopengine PRIVATE -O3)
target_link_libraries(loopengine PRIVATE aaudio log)
# Android 15+ phones with 16 KB memory pages need 16 KB aligned libraries
target_link_options(loopengine PRIVATE -Wl,-z,max-page-size=16384)
