################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (13.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../Core/Src/app.c \
../Core/Src/display_controller.c \
../Core/Src/dma.c \
../Core/Src/elevator_display.c \
../Core/Src/frame_throttle.c \
../Core/Src/gpio.c \
../Core/Src/main.c \
../Core/Src/rs485_protocol.c \
../Core/Src/rs485_receiver.c \
../Core/Src/rs485_rx_core.c \
../Core/Src/segment_patterns.c \
../Core/Src/spi.c \
../Core/Src/st7796.c \
../Core/Src/stm32f4xx_hal_msp.c \
../Core/Src/stm32f4xx_it.c \
../Core/Src/syscalls.c \
../Core/Src/sysmem.c \
../Core/Src/system_stm32f4xx.c \
../Core/Src/usart.c 

OBJS += \
./Core/Src/app.o \
./Core/Src/display_controller.o \
./Core/Src/dma.o \
./Core/Src/elevator_display.o \
./Core/Src/frame_throttle.o \
./Core/Src/gpio.o \
./Core/Src/main.o \
./Core/Src/rs485_protocol.o \
./Core/Src/rs485_receiver.o \
./Core/Src/rs485_rx_core.o \
./Core/Src/segment_patterns.o \
./Core/Src/spi.o \
./Core/Src/st7796.o \
./Core/Src/stm32f4xx_hal_msp.o \
./Core/Src/stm32f4xx_it.o \
./Core/Src/syscalls.o \
./Core/Src/sysmem.o \
./Core/Src/system_stm32f4xx.o \
./Core/Src/usart.o 

C_DEPS += \
./Core/Src/app.d \
./Core/Src/display_controller.d \
./Core/Src/dma.d \
./Core/Src/elevator_display.d \
./Core/Src/frame_throttle.d \
./Core/Src/gpio.d \
./Core/Src/main.d \
./Core/Src/rs485_protocol.d \
./Core/Src/rs485_receiver.d \
./Core/Src/rs485_rx_core.d \
./Core/Src/segment_patterns.d \
./Core/Src/spi.d \
./Core/Src/st7796.d \
./Core/Src/stm32f4xx_hal_msp.d \
./Core/Src/stm32f4xx_it.d \
./Core/Src/syscalls.d \
./Core/Src/sysmem.d \
./Core/Src/system_stm32f4xx.d \
./Core/Src/usart.d 


# Each subdirectory must supply rules for building sources it contributes
Core/Src/%.o Core/Src/%.su Core/Src/%.cyclo: ../Core/Src/%.c Core/Src/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DUSE_HAL_DRIVER -DSTM32F411xE -c -I../Core/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc -I../Drivers/STM32F4xx_HAL_Driver/Inc/Legacy -I../Drivers/CMSIS/Device/ST/STM32F4xx/Include -I../Drivers/CMSIS/Include -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-Core-2f-Src

clean-Core-2f-Src:
	-$(RM) ./Core/Src/app.cyclo ./Core/Src/app.d ./Core/Src/app.o ./Core/Src/app.su ./Core/Src/display_controller.cyclo ./Core/Src/display_controller.d ./Core/Src/display_controller.o ./Core/Src/display_controller.su ./Core/Src/dma.cyclo ./Core/Src/dma.d ./Core/Src/dma.o ./Core/Src/dma.su ./Core/Src/elevator_display.cyclo ./Core/Src/elevator_display.d ./Core/Src/elevator_display.o ./Core/Src/elevator_display.su ./Core/Src/frame_throttle.cyclo ./Core/Src/frame_throttle.d ./Core/Src/frame_throttle.o ./Core/Src/frame_throttle.su ./Core/Src/gpio.cyclo ./Core/Src/gpio.d ./Core/Src/gpio.o ./Core/Src/gpio.su ./Core/Src/main.cyclo ./Core/Src/main.d ./Core/Src/main.o ./Core/Src/main.su ./Core/Src/rs485_protocol.cyclo ./Core/Src/rs485_protocol.d ./Core/Src/rs485_protocol.o ./Core/Src/rs485_protocol.su ./Core/Src/rs485_receiver.cyclo ./Core/Src/rs485_receiver.d ./Core/Src/rs485_receiver.o ./Core/Src/rs485_receiver.su ./Core/Src/rs485_rx_core.cyclo ./Core/Src/rs485_rx_core.d ./Core/Src/rs485_rx_core.o ./Core/Src/rs485_rx_core.su ./Core/Src/segment_patterns.cyclo ./Core/Src/segment_patterns.d ./Core/Src/segment_patterns.o ./Core/Src/segment_patterns.su ./Core/Src/spi.cyclo ./Core/Src/spi.d ./Core/Src/spi.o ./Core/Src/spi.su ./Core/Src/st7796.cyclo ./Core/Src/st7796.d ./Core/Src/st7796.o ./Core/Src/st7796.su ./Core/Src/stm32f4xx_hal_msp.cyclo ./Core/Src/stm32f4xx_hal_msp.d ./Core/Src/stm32f4xx_hal_msp.o ./Core/Src/stm32f4xx_hal_msp.su ./Core/Src/stm32f4xx_it.cyclo ./Core/Src/stm32f4xx_it.d ./Core/Src/stm32f4xx_it.o ./Core/Src/stm32f4xx_it.su ./Core/Src/syscalls.cyclo ./Core/Src/syscalls.d ./Core/Src/syscalls.o ./Core/Src/syscalls.su ./Core/Src/sysmem.cyclo ./Core/Src/sysmem.d ./Core/Src/sysmem.o ./Core/Src/sysmem.su ./Core/Src/system_stm32f4xx.cyclo ./Core/Src/system_stm32f4xx.d ./Core/Src/system_stm32f4xx.o ./Core/Src/system_stm32f4xx.su ./Core/Src/usart.cyclo ./Core/Src/usart.d ./Core/Src/usart.o ./Core/Src/usart.su

.PHONY: clean-Core-2f-Src

