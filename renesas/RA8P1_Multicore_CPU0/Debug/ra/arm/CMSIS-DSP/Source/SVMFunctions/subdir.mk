################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_init_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_init_f32.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_predict_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_predict_f32.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_init_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_init_f32.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_predict_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_predict_f32.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_init_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_init_f32.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_predict_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_predict_f32.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_init_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_init_f32.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_predict_f16.c \
../ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_predict_f32.c 

C_DEPS += \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_init_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_init_f32.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_predict_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_predict_f32.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_init_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_init_f32.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_predict_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_predict_f32.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_init_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_init_f32.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_predict_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_predict_f32.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_init_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_init_f32.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_predict_f16.d \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_predict_f32.d 

CREF += \
RA8P1_Multicore_CPU0.cref 

OBJS += \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_init_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_init_f32.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_predict_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_linear_predict_f32.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_init_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_init_f32.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_predict_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_polynomial_predict_f32.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_init_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_init_f32.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_predict_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_rbf_predict_f32.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_init_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_init_f32.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_predict_f16.o \
./ra/arm/CMSIS-DSP/Source/SVMFunctions/arm_svm_sigmoid_predict_f32.o 

MAP += \
RA8P1_Multicore_CPU0.map 


# Each subdirectory must supply rules for building sources it contributes
ra/arm/CMSIS-DSP/Source/SVMFunctions/%.o: ../ra/arm/CMSIS-DSP/Source/SVMFunctions/%.c
	@echo 'Building file: $<'
	$(file > $@.in,-mcpu=cortex-m85 -mthumb -mlittle-endian -mfloat-abi=hard -Og -ffunction-sections -fdata-sections -fno-strict-aliasing -fmessage-length=0 -funsigned-char -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Waggregate-return -Wno-parentheses-equality -Wfloat-equal -g3 -std=c99 -flax-vector-conversions -fshort-enums -fno-unroll-loops -w -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra_gen" -I"." -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra_cfg\\fsp_cfg\\bsp" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra_cfg\\fsp_cfg" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS_6\\CMSIS\\Core\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\src" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\inc" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\inc\\api" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\inc\\instances" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-DSP\\PrivateInclude" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-DSP\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\fsp\\src\\rm_ethosu" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\tflite-micro" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ruy" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\gemmlowp" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-driver\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\layer_by_layer_profiler\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\ethosu_monitor\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\ethosu_profiler\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\crc\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\ethos-u-core-software\\lib\\arm_profiler\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-View\\EventRecorder\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-View\\EventRecorder\\Config" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\npu\\flatbuffers\\include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-NN\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU0\\ra\\arm\\CMSIS-NN" -D_RENESAS_RA_ -D_RA_CORE=CPU0 -D_RA_ORDINAL=1 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -x c "$<" -c -o "$@")
	@clang --target=arm-none-eabi @"$@.in"

