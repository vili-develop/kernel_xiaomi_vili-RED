# CHANGELOG - RED Kernel for Xiaomi Mi 11T Pro (vili)

Device: Xiaomi Mi 11T Pro (vili) | SoC: Qualcomm Snapdragon 888 (SM8350) | Kernel Version: 5.4.x | Build Target: Android 12+  

---

## 🚀 Version 2025.08.08
- ✅ Integrate google security patches(5.4.296)

---

## 🚀 Version 2025.08.01
- ✅ Possibly fixed Instagram video upload transcoding error
- ✅ Reduce voltage steps for 855MHz and 900MHz for V1
- ✅ Removed sustained high frequencies for stability and thermal

---

## 🚀 Version 2025.07.27
- ✅ Hybrid governor + auto-scaling system for overclocking
- ✅ Reduce voltage steps for 855MHz and 900MHz
- ✅ Update ksu driver
- ✅ Integrate google security patches(5.4.295)

---

## 🚀 Version 2025.06.22
- ✅ Switch to snapdragon LLVM 19 for qualcomm optimizations
- ✅ Enable cortex-x1 optimiation
- ✅ CONFIG_HZ set to 1000 for increase touch resp
- ✅ CMA size MB increase to 64 from 12

---

## 🚀 Version 2025.06.20
- ✅ Fixed battery usage indicators
- ✅ Fix Rapid/Fast charging 
- ✅ Enable additional Touch and FP modules
- ✅ Performance optimzations

---

## 🚀 Version 2025.06.13
- ✅ Updated clang LLVM 20.1.6
- ✅ Power-efficient workqueues by default
- ✅ TEO governor for better idle power management
- ✅ MQ-Deadline I/O scheduler for power-efficient storage access

---

## 🚀 Version 2025.06.12
- ✅ Enable ENCS for VOIP to fix echoes
- ✅ Enable USERFAULD for user-space applications to handle page faults
- ✅ Enable FIQ for low input latency.

---

## 🚀 Version 2025.06.11 (Update 2)
- ✅ Remove vendor_boot patching as it's breaking device boot randomly
- ✅ Enable thermal locking
- ✅ Set TCP congestion algorithm to cubic
- ✅ Switch to CONFIG_QTI_BATTERY_CHARGER from CONFIG_QTI_BATTERY_CHARGER_ODIN
- ✅ Added missing POWER_RESET configurations
- ✅ Enable THERMAL_STATISTICS

---

## 🚀 Version 2025.06.11 - Major Performance & Audio Overhaul

### 🔧 CRITICAL FIXES

### Audio System Resolution
- Resolved "ASoC: unknown pin WSA_SPK1 OUT" and "WSA_SPK2 OUT" errors 
- Added conditional compilation to exclude WSA pin configuration for vili devices
- vili uses CS35L41 amplifiers instead of WSA speakers
- Complete audio system functionality restored

---

### ⚡ PERFORMANCE OPTIMIZATIONS

### Memory Performance Enhancements
- Improved memory performance for large allocations
- Better benchmark memory bandwidth

### RCU Performance Tuning
- Reduced RCU latency impact on performance

---

### 🐛 KNOWN ISSUES RESOLVED

- ✅ Audio WSA pin errors - FIXED
- ✅ CS35L41 amplifier support - CONFIRMED

---

### 🔮 FUTURE DEVELOPMENT
#### Planned Optimizations
- CPU frequency scaling fine-tuning
- GPU performance optimizations
- Memory bandwidth enhancements
- Thermal management improvements

---

Build Date: June 11, 2025  | Compiler: Google Clang with LLVM | Target: Xiaomi Xiaomi Mi 11T Pro (vili) | Status: Experimental ✅

---

*For technical support or questions, reach out to me @ t.me/kknixx.*
