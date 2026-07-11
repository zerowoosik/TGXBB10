APP_NAME := TGXBB10
APP_ID := com.tgxbb10.tdlibtest
BBNDK ?= C:/bbndk_api
SHELL := C:/Windows/System32/cmd.exe
.SHELLFLAGS := /C
HOST_BIN := $(BBNDK)/host_10_3_1_12/win32/x86/usr/bin
QMAKE := $(HOST_BIN)/qmake.exe
MAKE := $(HOST_BIN)/make.exe
PACKAGER := $(HOST_BIN)/blackberry-nativepackager.bat
QMAKE_SPEC := $(BBNDK)/target_10_3_1_995/qnx6/usr/share/qt4/mkspecs/blackberry-armv7le-qcc

BAR_DEBUG := $(APP_NAME)-Device-Debug.bar
BAR_RELEASE := $(APP_NAME)-Device-Release-unsigned.bar
BAR_DEBUG_DESCRIPTOR := bar-descriptor-debug.xml

.PHONY: all qmake compat gcc9-runtime rebuild-gcc9-runtime check-runtime debug release clean icon-dev icon-release debug-descriptor package-debug package-debug-full package-dev package-release package-release-full package-pushd list-bar list-manifest

all: debug

qmake:
	$(QMAKE) -spec $(QMAKE_SPEC) CONFIG+=debug_and_release CONFIG+=device -o arm/Makefile $(APP_NAME).pro

compat:
	$(HOST_BIN)/qcc.exe -Vgcc_ntoarmv7le -Wl,-E -o tdprobe src/tdprobe.c -lstdc++

gcc9-runtime:
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Ensure-Gcc9Runtime.ps1

rebuild-gcc9-runtime:
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Ensure-Gcc9Runtime.ps1 -Force

check-runtime:
	@if exist lib\libstdc++.so.6 (powershell.exe -ExecutionPolicy Bypass -File tools\Check-TGXBB10-Runtime.ps1 -RuntimePath lib\libstdc++.so.6) else (echo WARNING: lib\libstdc++.so.6 is not bundled; device smoke test will probe system libstdc++.so.6.)

icon-dev:
	@if exist icon-debug.png (copy /Y icon-debug.png icon.png >NUL && echo using icon-debug.png for debug package) else (echo WARNING: icon-debug.png missing; using existing icon.png for debug package)

icon-release:
	@if exist icon-release.png (copy /Y icon-release.png icon.png >NUL && echo using icon-release.png for release package) else (echo WARNING: icon-release.png missing; using existing icon.png for release package)

debug-descriptor:
	powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$$d = Get-Content -Raw bar-descriptor.xml; $$d = $$d -replace '<id>com\.tgxbb10\.tdlibtest</id>', '<id>com.tgxbb10.tdlibtest.debug</id>'; $$d = $$d -replace '(?<=invoke-target id=\x22)com\.tgxbb10\.tdlibtest(?=\x22)', 'com.tgxbb10.tdlibtest.debug'; $$d = $$d -replace '<name>Telegram X BB10</name>', '<name>Telegram X BB10 D</name>'; Set-Content -Encoding UTF8 $(BAR_DEBUG_DESCRIPTOR) $$d"

JOBS ?= 8

debug: qmake
	$(MAKE) -j$(JOBS) -C arm debug

release: qmake
	$(MAKE) -j$(JOBS) -C arm release

clean:
	-$(MAKE) -C arm clean

package-dev: icon-dev debug-descriptor gcc9-runtime compat debug check-runtime
	$(PACKAGER) -package $(BAR_DEBUG) -devMode -configuration Device-Debug $(BAR_DEBUG_DESCRIPTOR)

package-debug: package-dev

package-debug-full: rebuild-gcc9-runtime package-dev

package-release: icon-release gcc9-runtime compat release check-runtime
	$(PACKAGER) -package $(BAR_RELEASE) -devMode -configuration Device-Release bar-descriptor.xml

package-pushd: gcc9-runtime
	$(PACKAGER) -package TGXBB10-Pushd-Device.bar -devMode -configuration Device-Debug bar-descriptor-pushd.xml

package-release-full: rebuild-gcc9-runtime package-release

list-bar: package-dev
	$(PACKAGER) -list $(BAR_DEBUG)

list-manifest: package-dev
	$(PACKAGER) -listManifest $(BAR_DEBUG)
