################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/Hardware/LED.c \
../src/Hardware/PCM5102.c \
../src/Hardware/ST7735S.c \
../src/Hardware/SysTick.c \
../src/Hardware/W25Q256.c \
../src/Hardware/W9812G2KB_SDRAM.c \
../src/Hardware/camera_sensor.c \
../src/Hardware/ceu_app.c \
../src/Hardware/inmp441_i2s.c \
../src/Hardware/sg90.c \
../src/Hardware/uart.c 

C_DEPS += \
./src/Hardware/LED.d \
./src/Hardware/PCM5102.d \
./src/Hardware/ST7735S.d \
./src/Hardware/SysTick.d \
./src/Hardware/W25Q256.d \
./src/Hardware/W9812G2KB_SDRAM.d \
./src/Hardware/camera_sensor.d \
./src/Hardware/ceu_app.d \
./src/Hardware/inmp441_i2s.d \
./src/Hardware/sg90.d \
./src/Hardware/uart.d 

CREF += \
RA8P1_Multicore_CPU0.cref 

OBJS += \
./src/Hardware/LED.o \
./src/Hardware/PCM5102.o \
./src/Hardware/ST7735S.o \
./src/Hardware/SysTick.o \
./src/Hardware/W25Q256.o \
./src/Hardware/W9812G2KB_SDRAM.o \
./src/Hardware/camera_sensor.o \
./src/Hardware/ceu_app.o \
./src/Hardware/inmp441_i2s.o \
./src/Hardware/sg90.o \
./src/Hardware/uart.o 

MAP += \
RA8P1_Multicore_CPU0.map 


# Each subdirectory must supply rules for building sources it contributes
src/Hardware/%.o: ../src/Hardware/%.c
	@echo 'Building file: $<'
	$(file > $@.in,-mcpu=cortex-m85 -mthumb -mlittle-endian -mfloat-abi=hard -Og -ffunction-sections -fdata-sections -fno-strict-aliasing -fmessage-length=0 -funsigned-char -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Waggregate-return -Wno-parentheses-equality -Wfloat-equal -g3 -std=c99 -flax-vector-conversions -fshort-enums -fno-unroll-loops -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra_gen" -I"." -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra_cfg\\fsp_cfg\\bsp" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra_cfg\\fsp_cfg" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS_6\\CMSIS\\Core\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\src" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\inc" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\inc\\api" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\inc\\instances" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-DSP\\PrivateInclude" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-DSP\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\src\\rm_ethosu" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\tflite-micro" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ruy" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\gemmlowp" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-driver\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\layer_by_layer_profiler\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\ethosu_monitor\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\ethosu_profiler\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\crc\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\arm_profiler\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-View\\EventRecorder\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-View\\EventRecorder\\Config" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\flatbuffers\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-NN\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-NN" -D_RENESAS_RA_ -D_RA_CORE=CPU0 -D_RA_ORDINAL=1 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -x c "$<" -c -o "$@")
	@clang --target=arm-none-eabi @"$@.in"

