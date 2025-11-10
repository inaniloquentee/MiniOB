#!/bin/bash
# 修复构建问题的脚本

set -e

echo "=== 修复MiniOB构建问题 ==="
echo ""

# 获取项目根目录
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
echo "项目根目录: $PROJECT_ROOT"

# 检查jsoncpp库是否存在
JSONCPP_LIB="$PROJECT_ROOT/deps/3rd/jsoncpp/build/lib/libjsoncpp.a"
if [ ! -f "$JSONCPP_LIB" ]; then
    echo "错误: jsoncpp库文件不存在: $JSONCPP_LIB"
    echo "正在构建jsoncpp..."
    cd "$PROJECT_ROOT/deps/3rd/jsoncpp"
    mkdir -p build
    cd build
    cmake -DJSONCPP_WITH_TESTS=OFF -DJSONCPP_WITH_POST_BUILD_UNITTEST=OFF -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON ..
    make -j$(nproc)
    echo "jsoncpp构建完成"
else
    echo "✓ jsoncpp库文件已存在: $JSONCPP_LIB"
fi

# 清理构建目录
echo ""
echo "清理旧的构建缓存..."
cd "$PROJECT_ROOT"
rm -rf build_debug/CMakeCache.txt build_debug/CMakeFiles 2>/dev/null || true
rm -rf build_release/CMakeCache.txt build_release/CMakeFiles 2>/dev/null || true

# 重新配置CMake
echo ""
echo "重新配置CMake..."
if [ -L "build" ] && [ -d "build_debug" ]; then
    BUILD_TYPE="debug"
elif [ -L "build" ] && [ -d "build_release" ]; then
    BUILD_TYPE="release"
else
    BUILD_TYPE="debug"
fi

echo "构建类型: $BUILD_TYPE"
cd "$PROJECT_ROOT"

# 使用build.sh重新配置，或者直接运行cmake
if [ -f "build.sh" ]; then
    echo "使用build.sh重新配置..."
    bash build.sh $BUILD_TYPE
else
    echo "直接运行cmake..."
    mkdir -p build_${BUILD_TYPE}
    cd build_${BUILD_TYPE}
    cmake -S "$PROJECT_ROOT" -DCMAKE_BUILD_TYPE=${BUILD_TYPE^}
fi

echo ""
echo "=== 配置完成 ==="
echo "现在可以运行: make -C build_${BUILD_TYPE}"

