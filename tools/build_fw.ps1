# 用 Pico SDK 重新配置并编译固件（输出到 build2/，不动用户原来的 build/）
$ErrorActionPreference = 'Stop'
$sdk   = "$env:USERPROFILE\.pico-sdk"
$cmake = "$sdk\cmake\v3.31.5\bin\cmake.exe"
$ninja = "$sdk\ninja\v1.12.1\ninja.exe"
$tool  = "$sdk\toolchain\14_2_Rel1"
$env:PATH = "$tool\bin;$sdk\ninja\v1.12.1;$env:PATH"

& $cmake -S . -B build2 -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DPICO_BOARD=pico `
    "-DPICO_SDK_PATH=$sdk\sdk\2.2.0" `
    "-DCMAKE_MAKE_PROGRAM=$ninja" `
    "-DCMAKE_C_COMPILER=$tool\bin\arm-none-eabi-gcc.exe" `
    "-DCMAKE_CXX_COMPILER=$tool\bin\arm-none-eabi-g++.exe" *>&1 |
    Tee-Object -FilePath build2-config.log

& $cmake --build build2 *>&1 | Tee-Object -FilePath build2-build.log

Write-Output "BUILD_DONE exit=$LASTEXITCODE"
