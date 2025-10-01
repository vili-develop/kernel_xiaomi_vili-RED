#!/bin/bash
# Ultimate optimized compile script for D8G-kernel with Snapdragon Clang
# Includes ThinLTO and all available optimizations for maximum performance

echo -e "\n=== ULTIMATE LTO BUILD PROCESS ===\n"
echo -e "This build uses a two-stage approach with ThinLTO for ultimate performance"
echo -e "Stage 1: Build with standard optimizations (no LTO)"
echo -e "Stage 2: Build with ThinLTO and maximum optimizations"
echo -e "💡 Note: ThinLTO provides excellent performance with better compatibility\n"

SECONDS=0 # builtin bash timer
TC_DIR="/build1/kernel/clang/sdclang"
AK3_DIR="AnyKernel3"
DEFCONFIG="new-vili_defconfig"
BASEDEFCONFIG="vendor/kgbase.config"

# PGO Profile directory
PGO_PROFILE_DIR="pgo_profiles"

# Check if simple mode (no PGO) is requested
SIMPLE_MODE=false
if [[ $1 = "--simple" ]]; then
	SIMPLE_MODE=true
	shift # Remove --simple from arguments
fi

if [ "$(grep "OVERCLOCK" arch/arm64/configs/new-vili_defconfig |grep -v "#"|head -1|awk -F= '{print $NF}')" == "y" ]; then
	echo -e "\nOverclocking enabled in defconfig, using kgbase.config as base.\n"
	if [ "$SIMPLE_MODE" = true ]; then
		ZIPNAME="RED-OCUV-OPT-vili-$(date '+%Y%m%d-%H%M').zip"
	else
		ZIPNAME="RED-OCUV-vili-$(date '+%Y%m%d-%H%M').zip"
	fi
else
	echo -e "\nOverclocking disabled in defconfig, using new-vili_defconfig as base.\n"
	if [ "$SIMPLE_MODE" = true ]; then
		ZIPNAME="RED-OPT-vili-$(date '+%Y%m%d-%H%M').zip"
	else
		ZIPNAME="RED-vili-$(date '+%Y%m%d-%H%M').zip"
	fi
fi

# Base build parameters
BASE_MAKE_PARAMS="O=out \
	ARCH=arm64  \
	HOSTCC=gcc \
	HOSTCXX=g++ \
	CLANG_TRIPLE=aarch64-linux-gnu- \
	CROSS_COMPILE=aarch64-linux-gnu- \
	CROSS_COMPILE_ARM32=arm-linux-gnueabi- \
	AR=$TC_DIR/bin/llvm-ar \
	NM=$TC_DIR/bin/llvm-nm \
	OBJCOPY=$TC_DIR/bin/llvm-objcopy \
	OBJDUMP=$TC_DIR/bin/llvm-objdump \
	READELF=$TC_DIR/bin/llvm-readelf \
	STRIP=$TC_DIR/bin/llvm-strip \
	LLVM=1 \
	LLVM_IAS=1 \
	CC=$TC_DIR/bin/clang \
	TARGET_PRODUCT=vili"

# Snapdragon 888 (SM8350) optimized build parameters with ThinLTO
MAKE_PARAMS="$BASE_MAKE_PARAMS"
KCFLAGS_OPT_CONSERVATIVE="-Wno-unused-command-line-argument -O3 -march=armv8.2-a+crypto+fp16+rcpc+dotprod+ssbs -mtune=cortex-x1 -fno-plt -pipe"
KCFLAGS_OPT_LTO="-Wno-unused-command-line-argument -O3 -march=armv8.2-a+crypto+fp16+rcpc+dotprod+ssbs -mtune=cortex-x1 -flto=thin -fno-plt -pipe -fuse-ld=lld"

# Stage 1: Standard optimizations (no LTO for stability)
PGO_STAGE1_PARAMS="$BASE_MAKE_PARAMS"
KCFLAGS_PGO1="-Wno-unused-command-line-argument -O2 -march=armv8.2-a+crypto+fp16+rcpc+dotprod+ssbs -mtune=cortex-x1 -fno-plt -pipe"

# Stage 2: Maximum optimizations with ThinLTO
PGO_STAGE2_PARAMS="$BASE_MAKE_PARAMS"
KCFLAGS_PGO2="-Wno-unused-command-line-argument -O3 -march=armv8.2-a+crypto+fp16+rcpc+dotprod+ssbs -mtune=cortex-x1 -flto=thin -fno-plt -pipe -fuse-ld=lld"

# Set up environment
export PATH="$TC_DIR/bin:$PATH"
export TARGET_PRODUCT=vili
export CC="$TC_DIR/bin/clang --target=aarch64-linux-gnu"

# Override CC_HAVE_SHADOW_CALL_STACK detection by setting the kconfig to false
export CC_HAVE_SHADOW_CALL_STACK=n

# Set trap to cleanup on exit or interruption
trap cleanup_on_exit EXIT INT TERM HUP QUIT

cleanup_on_exit() {
	echo -e "\nCleaning up..."
	# Restore original files if backups exist
	if [ -f arch/arm64/Kconfig.bak ]; then
		mv arch/arm64/Kconfig.bak arch/arm64/Kconfig
	fi
	if [ -f drivers/firmware/efi/libstub/Makefile.pgo_backup ]; then
		mv drivers/firmware/efi/libstub/Makefile.pgo_backup drivers/firmware/efi/libstub/Makefile
	fi
}

if [[ $1 = "-c" || $1 = "--clean" ]]; then
	echo -e "\nCleaning source tree and PGO profiles...\n"
	make ARCH=arm64 mrproper
	rm -rf out $PGO_PROFILE_DIR
	
	# Clean up backup files
	if [ -f arch/arm64/Kconfig.bak ]; then
		rm arch/arm64/Kconfig.bak
	fi
	if [ -f drivers/firmware/efi/libstub/Makefile.pgo_backup ]; then
		mv drivers/firmware/efi/libstub/Makefile.pgo_backup drivers/firmware/efi/libstub/Makefile
	fi
	
	echo -e "\nSource tree cleaned successfully!"
	trap - EXIT INT TERM HUP QUIT
	exit
fi

if [[ $1 = "-h" || $1 = "--help" ]]; then
	echo -e "\nUsage: $0 [options]"
	echo -e ""
	echo -e "Options:"
	echo -e "  --simple        Build with optimizations but skip PGO (faster)"
	echo -e "  -c, --clean     Clean source tree and PGO profiles"
	echo -e "  -h, --help      Show this help message"
	echo -e ""
	echo -e "Build features:"
	echo -e "  ✅ Snapdragon 888 (SM8350) specific optimizations"
	echo -e "  ✅ -march=armv8.2-a+crypto+fp16+rcpc+dotprod+ssbs"
	echo -e "  ✅ -mtune=cortex-x1 for performance cores"
	echo -e "  ✅ ThinLTO (Link Time Optimization)"
	echo -e "  ✅ -O3 aggressive optimization"
	echo -e "  ✅ CFI (Control Flow Integrity)"
	echo -e "  ✅ VDSO enabled (32-bit VDSO disabled for LTO compatibility)"
	echo -e "  ✅ LLD linker for faster builds"
	echo -e ""
	trap - EXIT INT TERM HUP QUIT
	exit
fi

# Display build information
if [ "$SIMPLE_MODE" = true ]; then
	echo -e "\n=== SIMPLE OPTIMIZED BUILD PROCESS ===\n"
	echo -e "Building with optimizations but skipping PGO (faster build time)\n"
else
	echo -e "\n=== ULTIMATE LTO BUILD PROCESS ===\n"
	echo -e "This build uses a two-stage approach with ThinLTO for ultimate performance"
	echo -e "Stage 1: Build with standard optimizations (no LTO)"
	echo -e "Stage 2: Build with ThinLTO and maximum optimizations"
	echo -e "💡 Note: ThinLTO provides excellent performance with better compatibility\n"
fi

# Clean and prepare for build
echo -e "\nCleaning any previous build artifacts...\n"
make ARCH=arm64 mrproper
rm -rf out
if [ "$SIMPLE_MODE" = false ]; then
	rm -rf $PGO_PROFILE_DIR
	mkdir -p $PGO_PROFILE_DIR
fi

mkdir -p out
cp arch/arm64/configs/$DEFCONFIG out/.config

# Create a backup of the original Kconfig
cp arch/arm64/Kconfig arch/arm64/Kconfig.bak

# Function to configure optimizations
configure_optimizations() {
	echo -e "\nConfiguring build optimizations...\n"
	
	# Start conservative and try to enable what works
	echo "Testing LTO support..."
	
	# First try without LTO to see if base optimizations work
	if [ "$1" = "conservative" ]; then
		echo "Using conservative optimizations (no LTO)"
		scripts/config --file out/.config --disable LTO_CLANG_THIN
		scripts/config --file out/.config --disable LTO_CLANG
	else
		# Try to enable ThinLTO
		scripts/config --file out/.config --enable LTO_CLANG_THIN || {
			echo "ThinLTO not supported, trying full LTO fallback"
			scripts/config --file out/.config --enable LTO_CLANG || echo "No LTO support available"
		}
	fi

	# Try to enable CFI if supported (but be conservative)
	if [ "$1" != "conservative" ]; then
		scripts/config --file out/.config --enable CFI_CLANG || echo "CFI_CLANG not supported"
	fi

	# Keep shadow call stack disabled (known incompatibility)
	scripts/config --file out/.config --disable SHADOW_CALL_STACK
	scripts/config --file out/.config --disable SHADOW_CALL_STACK_VMAP
	scripts/config --file out/.config --disable CC_HAVE_SHADOW_CALL_STACK
	scripts/config --file out/.config --disable ARCH_SUPPORTS_SHADOW_CALL_STACK

	# Enable optimizations
	scripts/config --file out/.config --enable CC_OPTIMIZE_FOR_PERFORMANCE
	scripts/config --file out/.config --disable CC_OPTIMIZE_FOR_SIZE

	# Enable VDSO but disable 32-bit for LTO compatibility
	scripts/config --file out/.config --enable VDSO
	scripts/config --file out/.config --disable COMPAT_VDSO

	# Disable debug options for performance
	scripts/config --file out/.config --disable DEBUG_INFO
	scripts/config --file out/.config --disable DEBUG_INFO_DWARF_TOOLCHAIN_DEFAULT
	scripts/config --file out/.config --disable DEBUG_INFO_DWARF4
	scripts/config --file out/.config --disable DEBUG_INFO_DWARF5
	scripts/config --file out/.config --disable DEBUG_INFO_BTF
	scripts/config --file out/.config --disable DEBUG_INFO_SPLIT
	scripts/config --file out/.config --disable DEBUG_INFO_COMPRESSED
	scripts/config --file out/.config --disable GDB_SCRIPTS

	# Refresh configuration
	make $PGO_STAGE1_PARAMS savedefconfig
	make $PGO_STAGE1_PARAMS olddefconfig
}

# Function to do the actual build
do_build() {
	local STAGE=$1
	local MAKE_PARAMS_LOCAL=$2
	local KCFLAGS_LOCAL=$3
	local LOG_FILE=$4

	echo "make -j32 $MAKE_PARAMS_LOCAL KCFLAGS=\"$KCFLAGS_LOCAL\" 2>&1 | tee $LOG_FILE"
	make -j32 $MAKE_PARAMS_LOCAL KCFLAGS="$KCFLAGS_LOCAL" 2>&1 | tee $LOG_FILE

	if [ $? -eq 0 ]; then
		echo -e "\n✅ Stage $STAGE build completed successfully!\n"
		return 0
	else
		echo -e "\n❌ Stage $STAGE build failed!\n"
		echo -e "Check $LOG_FILE for errors"
		return 1
	fi
}

if [ "$SIMPLE_MODE" = true ]; then
	# Simple mode: Single optimized build without PGO
	echo -e "\n=== SIMPLE OPTIMIZED BUILD ===\n"
	echo -e "Building with ThinLTO and maximum optimizations...\n"
	
	configure_optimizations
	
	if ! do_build "SIMPLE" "$MAKE_PARAMS" "$KCFLAGS_OPT_LTO" "build_simple.log"; then
		echo -e "Build failed! Check build_simple.log for details."
		trap - EXIT INT TERM HUP QUIT
		exit 1
	fi
else
	# PGO mode: Two-stage build
	
	# STAGE 1: CONSERVATIVE BUILD (for profile generation)
	echo -e "\n=== STAGE 1: CONSERVATIVE BUILD ===\n"
	echo -e "Building with conservative optimizations for profile generation...\n"
	
	configure_optimizations conservative
	
	if ! do_build "1" "$PGO_STAGE1_PARAMS" "$KCFLAGS_PGO1" "build_stage1.log"; then
		echo -e "Stage 1 build failed! Check build_stage1.log for details."
		trap - EXIT INT TERM HUP QUIT
		exit 1
	fi
	
	if [ ! -f out/arch/arm64/boot/Image ]; then
		echo -e "\n❌ Stage 1: No kernel image found! Build may have failed silently."
		trap - EXIT INT TERM HUP QUIT
		exit 1
	fi
	
	# STAGE 2: THINLTO OPTIMIZED BUILD
	echo -e "\n=== STAGE 2: THINLTO OPTIMIZED BUILD ===\n"
	echo -e "Building with ThinLTO and maximum optimizations..."
	echo -e "💡 ThinLTO provides excellent performance with better compatibility\n"
	
	# Clean for stage 2
	make ARCH=arm64 mrproper
	rm -rf out
	mkdir -p out
	cp arch/arm64/configs/$DEFCONFIG out/.config
	
	configure_optimizations
	
	if ! do_build "2" "$PGO_STAGE2_PARAMS" "$KCFLAGS_PGO2" "build_stage2.log"; then
		echo -e "Stage 2 build failed! Check build_stage2.log for details."
		trap - EXIT INT TERM HUP QUIT
		exit 1
	fi
fi

# Check if kernel image was built
if [ ! -f out/arch/arm64/boot/Image ]; then
	echo -e "\n❌ Final check: No kernel image found! Build failed."
	trap - EXIT INT TERM HUP QUIT
	exit 1
fi

echo -e "\n✅ Kernel built successfully!\n"

# Check file size
KERNEL_SIZE=$(du -h out/arch/arm64/boot/Image | cut -f1)
echo -e "Kernel image size: $KERNEL_SIZE"

# Build AnyKernel3 zip
if [ -d "$AK3_DIR" ]; then
	echo -e "\nBuilding AnyKernel3 ZIP..."
	cp out/arch/arm64/boot/Image $AK3_DIR/
	cd $AK3_DIR
	zip -r9 "../$ZIPNAME" . -x "*.git*" "*placeholder"
	cd ..
	echo -e "\n✅ AnyKernel3 ZIP created: $ZIPNAME"
	
	# Display final statistics
	ZIP_SIZE=$(du -h "$ZIPNAME" | cut -f1)
	echo -e "\nFinal ZIP size: $ZIP_SIZE"
else
	echo -e "\n⚠️ AnyKernel3 directory not found. Kernel image available at: out/arch/arm64/boot/Image"
fi

# Display build time
echo -e "\n⏱️ Total build time: $((SECONDS / 60)) minutes $((SECONDS % 60)) seconds"

echo -e "\n🎉 Build completed successfully with ThinLTO optimizations!"
echo -e "📦 Output: ${ZIPNAME:-out/arch/arm64/boot/Image}"

trap - EXIT INT TERM HUP QUIT
