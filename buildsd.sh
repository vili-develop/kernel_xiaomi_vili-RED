#!/bin/bash
# Compile script for D8G-kernel
# 
# NOTE: For maximum performance with Snapdragon Clang, use buildsd-optimized.sh instead!
# The optimized script includes PGO, LTO, and all available optimizations.
# 
# Usage:
#   ./buildsd-optimized.sh          # Standard optimized build
#   ./buildsd-optimized.sh --pgo    # PGO + LTO build (experimental)
#   ./buildsd-optimized.sh --help   # Show all options
#

SECONDS=0 # builtin bash timer
# TC_DIR="/build1/kernel/gclang"
TC_DIR="/build1/kernel/clang/sdclang"
AK3_DIR="AnyKernel3"
# DEFCONFIG="vendor/vili-qgki_defconfig"
DEFCONFIG="new-vili_defconfig"
# DEFCONFIG="kangaroox-vili_defconfig"
BASEDEFCONFIG="vendor/kgbase.config"

if [ "$(grep "OVERCLOCK" arch/arm64/configs/new-vili_defconfig |grep -v "#"|head -1|awk -F= '{print $NF}')" == "y" ]; then
	echo -e "\nOverclocking enabled in defconfig, using kgbase.config as base.\n"
	ZIPNAME="RED-OCUV-vili-$(date '+%Y%m%d-%H%M').zip"
else
	echo -e "\nOverclocking disabled in defconfig, using new-vili_defconfig as base.\n"
	ZIPNAME="RED-vili-$(date '+%Y%m%d-%H%M').zip"
fi
# ZIPNAME="RED-vili-$(date '+%Y%m%d-%H%M').zip"

MAKE_PARAMS="O=out \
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
	KCFLAGS='-Wno-unused-command-line-argument' \
	TARGET_PRODUCT=vili"

export PATH="$TC_DIR/bin:$PATH"
export TARGET_PRODUCT=vili
export CC="$TC_DIR/bin/clang --target=aarch64-linux-gnu"

# Override CC_HAVE_SHADOW_CALL_STACK detection by setting the kconfig to false
export CC_HAVE_SHADOW_CALL_STACK=n

if [[ $1 = "-c" || $1 = "--clean" ]]; then
	echo -e "\nCleaning source tree...\n"
	make ARCH=arm64 mrproper
	rm -rf out
	echo -e "\nSource tree cleaned successfully!"
	exit
fi

if [[ $1 = "-r" || $1 = "--regen" ]]; then
	rm -rf out
	mkdir -p out
	cp arch/arm64/configs/$BASEDEFCONFIG out/.config
	make $MAKE_PARAMS olddefconfig
	# cat out/.config | sed 's/\=m/\=y/g' | tee out/.config 
	make $MAKE_PARAMS savedefconfig
	cp out/.config ./arch/arm64/configs/$DEFCONFIG
	echo -e "\nSuccessfully regenerated defconfig at $DEFCONFIG"
	exit
fi

# Clean and prepare for build
echo -e "\nCleaning any previous build artifacts...\n"
make ARCH=arm64 mrproper
rm -rf out

mkdir -p out
cp arch/arm64/configs/$DEFCONFIG out/.config

# Create a backup of the original Kconfig
cp arch/arm64/Kconfig arch/arm64/Kconfig.bak

# Disable shadow call stack forcing for Snapdragon Clang compatibility
sed -i 's/select SHADOW_CALL_STACK/# select SHADOW_CALL_STACK - disabled for Snapdragon Clang/' arch/arm64/Kconfig
sed -i 's/def_bool $(cc-option, -fsanitize=shadow-call-stack -ffixed-x18)/def_bool n/' arch/arm64/Kconfig

# Disable shadow call stack for Snapdragon Clang compatibility using scripts/config
scripts/config --file out/.config --disable SHADOW_CALL_STACK
scripts/config --file out/.config --disable SHADOW_CALL_STACK_VMAP
scripts/config --file out/.config --disable LTO_CLANG
scripts/config --file out/.config --disable CFI_CLANG
scripts/config --file out/.config --disable CC_HAS_BRANCH_PROT_PAC_RET
scripts/config --file out/.config --disable CC_HAS_SIGN_RETURN_ADDRESS
scripts/config --file out/.config --disable CC_HAVE_SHADOW_CALL_STACK
scripts/config --file out/.config --disable ARCH_SUPPORTS_SHADOW_CALL_STACK

make $MAKE_PARAMS olddefconfig

# Force disable shadow call stack again after olddefconfig (in case it gets re-enabled)
sed -i 's/CONFIG_SHADOW_CALL_STACK=y/# CONFIG_SHADOW_CALL_STACK is not set/' out/.config
sed -i 's/CONFIG_SHADOW_CALL_STACK_VMAP=y/# CONFIG_SHADOW_CALL_STACK_VMAP is not set/' out/.config
sed -i 's/CONFIG_CC_HAVE_SHADOW_CALL_STACK=y/# CONFIG_CC_HAVE_SHADOW_CALL_STACK is not set/' out/.config
sed -i 's/CONFIG_ARCH_SUPPORTS_SHADOW_CALL_STACK=y/# CONFIG_ARCH_SUPPORTS_SHADOW_CALL_STACK is not set/' out/.config

echo -e "\nStarting compilation...\n"
# MAKE WITH logs
set -o pipefail
make -j$(nproc --all) $MAKE_PARAMS 2>&1 | tee build.log

if [ "${PIPESTATUS[0]}" -ne 0 ]; then
	echo -e "\nCompilation failed! Check build.log for details."
	# Restore original Kconfig on failure
	if [ -f arch/arm64/Kconfig.bak ]; then
		mv arch/arm64/Kconfig.bak arch/arm64/Kconfig
	fi
	exit 1
fi
set +o pipefail
if [ $? -ne 0 ]; then
	echo -e "\nCompilation failed! Check build.log for details."
	# Restore original Kconfig on failure
	if [ -f arch/arm64/Kconfig.bak ]; then
		mv arch/arm64/Kconfig.bak arch/arm64/Kconfig
	fi
	exit 1
fi

# Restore original Kconfig on success
if [ -f arch/arm64/Kconfig.bak ]; then
	mv arch/arm64/Kconfig.bak arch/arm64/Kconfig
fi

kernel="out/arch/arm64/boot/Image"
cp $kernel AnyKernel3
cp out/arch/arm64/boot/dtb.img AnyKernel3/dtb.img
cp out/arch/arm64/boot/dtbo.img AnyKernel3/dtbo.img

cd AnyKernel3
zip -r9 "../$ZIPNAME" * -x .git README.md *placeholder
cd ..
echo -e "\nCompleted in $((SECONDS / 60)) minute(s) and $((SECONDS % 60)) second(s) !"
echo "Zip: $ZIPNAME"
