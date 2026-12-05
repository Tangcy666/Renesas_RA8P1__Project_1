################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/Hardware/ADC.c \
../src/Hardware/AHT20.c \
../src/Hardware/BH1750.c \
../src/Hardware/ESP8266.c \
../src/Hardware/GPT.c \
../src/Hardware/HMI.c \
../src/Hardware/KEY.c \
../src/Hardware/LED.c \
../src/Hardware/ML307C.c \
../src/Hardware/MQ2.c \
../src/Hardware/SysTick.c \
../src/Hardware/TTS.c \
../src/Hardware/buzzer.c \
../src/Hardware/mpu6050.c \
../src/Hardware/storage.c \
../src/Hardware/uart.c 

C_DEPS += \
./src/Hardware/ADC.d \
./src/Hardware/AHT20.d \
./src/Hardware/BH1750.d \
./src/Hardware/ESP8266.d \
./src/Hardware/GPT.d \
./src/Hardware/HMI.d \
./src/Hardware/KEY.d \
./src/Hardware/LED.d \
./src/Hardware/ML307C.d \
./src/Hardware/MQ2.d \
./src/Hardware/SysTick.d \
./src/Hardware/TTS.d \
./src/Hardware/buzzer.d \
./src/Hardware/mpu6050.d \
./src/Hardware/storage.d \
./src/Hardware/uart.d 

CREF += \
RA8P1_Multicore_CPU1.cref 

OBJS += \
./src/Hardware/ADC.o \
./src/Hardware/AHT20.o \
./src/Hardware/BH1750.o \
./src/Hardware/ESP8266.o \
./src/Hardware/GPT.o \
./src/Hardware/HMI.o \
./src/Hardware/KEY.o \
./src/Hardware/LED.o \
./src/Hardware/ML307C.o \
./src/Hardware/MQ2.o \
./src/Hardware/SysTick.o \
./src/Hardware/TTS.o \
./src/Hardware/buzzer.o \
./src/Hardware/mpu6050.o \
./src/Hardware/storage.o \
./src/Hardware/uart.o 

MAP += \
RA8P1_Multicore_CPU1.map 


# Each subdirectory must supply rules for building sources it contributes
src/Hardware/%.o: ../src/Hardware/%.c
	@echo 'Building file: $<'
	$(file > $@.in,-mcpu=cortex-m33 -mthumb -mlittle-endian -mfloat-abi=hard -mfpu=fpv5-sp-d16 -Og -ffunction-sections -fdata-sections -fno-strict-aliasing -fmessage-length=0 -funsigned-char -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Waggregate-return -Wno-parentheses-equality -Wfloat-equal -g3 -std=c99 -fshort-enums -fno-unroll-loops -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\ra_gen" -I"." -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\ra_cfg\\fsp_cfg\\bsp" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\ra_cfg\\fsp_cfg" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\ra\\arm\\CMSIS_6\\CMSIS\\Core\\Include" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\src" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\ra\\fsp\\inc" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\ra\\fsp\\inc\\api" -I"E:\\Renesas_Workspace\\RA8P1\\RA8P1_Test\\RA8P1_Multicore_CPU1\\ra\\fsp\\inc\\instances" -D_RENESAS_RA_ -D_RA_CORE=CPU1 -D_RA_ORDINAL=2 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -x c "$<" -c -o "$@")
	@clang --target=arm-none-eabi @"$@.in"

