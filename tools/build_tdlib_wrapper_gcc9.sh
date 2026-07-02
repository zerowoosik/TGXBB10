#!/usr/bin/env bash
set -euo pipefail

ARCHIVE_DIR="/root/toolchain-gcc9-archive/toolchain_transfer"
PERSIST="/work/tgxbb10-gcc9"
ROOT="${PERSIST}/root"
BBNDK="${PERSIST}/bbndk"
RUNTIME_DIR="/workspace/gcc9-runtime"
TDLIB_INSTALL="/workspace/.bb10-build/tdlib-build/install-bb10"
TDLIB_LIB_DIR="${RUNTIME_DIR}/tdlib-gcc9/lib"
TDLIB_COMPAT_DIR="${RUNTIME_DIR}/tdlib-compat"
LOG_DIR="/workspace/.bb10-build/tdlib-wrapper/logs"

mkdir -p "${ROOT}" "${BBNDK}/gcc9" "${RUNTIME_DIR}" "${TDLIB_LIB_DIR}" "${TDLIB_COMPAT_DIR}" "${LOG_DIR}"

if [ ! -x "${ROOT}/qnx800/bin/arm-blackberry-qnx8eabi-gcc" ]; then
  echo "== extract qnx800 toolchain =="
  tar xzf "${ARCHIVE_DIR}/qnx800_toolchain_20251026.tar.gz" -C "${ROOT}"
fi

if [ ! -e "${BBNDK}/gcc9/.extracted" ]; then
  echo "== extract gcc9 build environment =="
  tar xzf "${ARCHIVE_DIR}/gcc9_build_20251026.tar.gz" -C "${BBNDK}/gcc9"
  tar xzf "${ARCHIVE_DIR}/environment_and_docs_20251026.tar.gz" -C "${BBNDK}" || true
  touch "${BBNDK}/gcc9/.extracted"
fi

export QNX_HOST="${ROOT}/qnx800/x86_64-linux"
export QNX_TARGET="${ROOT}/qnx800/arm-blackberry-qnx8eabi"
export QNX_CONFIGURATION="${BBNDK}"
export QNX_PREBUILT="${QNX_HOST}/arm-blackberry-qnx8eabi"
export QNX_PREBUILT_GCCLIB="${QNX_HOST}/arm-blackberry-qnx8eabi/lib64/gcc/arm-blackberry-qnx8eabi/9.3.0"
export QNX_INC="${ROOT}/qnx800/include"
export LD_LIBRARY_PATH="${QNX_HOST}/arm-blackberry-qnx8eabi/lib64:${LD_LIBRARY_PATH:-}"
export PATH="${ROOT}/qnx800/bin:${PATH}"

echo "== compiler =="
arm-blackberry-qnx8eabi-g++ --version | sed -n '1p'

echo "== build tdlib_wrapper =="
arm-blackberry-qnx8eabi-g++ \
  -std=c++17 -O2 -Wall -Wextra \
  -o "${RUNTIME_DIR}/tdlib_wrapper" \
  "/workspace/src/tdlib_wrapper.cpp" \
  -lsocket

arm-blackberry-qnx8eabi-strip "${RUNTIME_DIR}/tdlib_wrapper" || true

echo "== stage TDLib GCC9 runtime =="
test -f "${TDLIB_INSTALL}/lib/libtdjson.so.1.8.65"
cp -f "${TDLIB_INSTALL}/lib/libtdjson.so.1.8.65" "${TDLIB_LIB_DIR}/libtdjson.so.1.8.65"
cp -f "${TDLIB_INSTALL}/lib/libtdjson.so.1.8.65" "${TDLIB_LIB_DIR}/libtdjson.so"
cp -f "${TDLIB_INSTALL}/lib/libtdjson.so.1.8.65" "${TDLIB_COMPAT_DIR}/libtdjson.so.1.8.61"

copy_first() {
  local dest="$1"
  shift
  local src
  for src in "$@"; do
    if [ -e "${src}" ]; then
      cp -f "${src}" "${TDLIB_LIB_DIR}/${dest}"
      echo "copied ${dest} <- ${src}"
      return 0
    fi
  done
  echo "WARN missing runtime dependency candidate for ${dest}" >&2
  return 0
}

copy_first "libstdc++.so.6" \
  "${QNX_PREBUILT}/lib/libstdc++.so.6" \
  "${QNX_PREBUILT}/lib64/libstdc++.so.6" \
  "${QNX_PREBUILT_GCCLIB}/libstdc++.so"

copy_first "libgcc_s.so.1" \
  "${QNX_PREBUILT}/lib/libgcc_s.so.1" \
  "${QNX_PREBUILT}/lib64/libgcc_s.so.1" \
  "${QNX_PREBUILT_GCCLIB}/libgcc_s.so"

copy_first "libssl.so.2" \
  "${QNX_TARGET}/usr/lib/libssl.so.2" \
  "${QNX_TARGET}/usr/lib/libssl.so"

copy_first "libcrypto.so.2" \
  "${QNX_TARGET}/usr/lib/libcrypto.so.2" \
  "${QNX_TARGET}/usr/lib/libcrypto.so"

copy_first "libz.so.2" \
  "${QNX_TARGET}/usr/lib/libz.so.2" \
  "${QNX_TARGET}/usr/lib/libz.so"

echo "== outputs =="
find "${RUNTIME_DIR}" -maxdepth 4 -type f -print -exec file {} \; | tee "${LOG_DIR}/outputs.log"

echo "== tdlib_wrapper deps =="
arm-blackberry-qnx8eabi-readelf -d "${RUNTIME_DIR}/tdlib_wrapper" | tee "${LOG_DIR}/tdlib_wrapper-readelf.log"

echo "== libtdjson deps =="
arm-blackberry-qnx8eabi-readelf -d "${TDLIB_LIB_DIR}/libtdjson.so.1.8.65" | tee "${LOG_DIR}/libtdjson-readelf.log"
