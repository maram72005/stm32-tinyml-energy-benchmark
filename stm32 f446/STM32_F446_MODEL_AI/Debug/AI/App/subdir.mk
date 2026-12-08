################################################################################
# Automatically-generated file. Do not edit!
# Toolchain: GNU Tools for STM32 (14.3.rel1)
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../AI/App/network.c \
../AI/App/network_data.c \
../AI/App/user_init.c 

OBJS += \
./AI/App/network.o \
./AI/App/network_data.o \
./AI/App/user_init.o 

C_DEPS += \
./AI/App/network.d \
./AI/App/network_data.d \
./AI/App/user_init.d 


# Each subdirectory must supply rules for building sources it contributes
AI/App/%.o AI/App/%.su AI/App/%.cyclo: ../AI/App/%.c AI/App/subdir.mk
	arm-none-eabi-gcc "$<" -mcpu=cortex-m4 -std=gnu11 -g3 -DDEBUG -DSTM32 -DSTM32F4 -DSTM32F446RETx -DNUCLEO_F446RE -c -I../Inc -I"C:/Users/Administrateur/Desktop/maram/master 1 s1/projet/stm32-tinyml-energy-benchmark/stm32 f446/STM32_F446_MODEL_AI/Drivers/CMSIS/Device/ST/STM32F4xx/Include" -I"C:/Users/Administrateur/Desktop/maram/master 1 s1/projet/stm32-tinyml-energy-benchmark/stm32 f446/STM32_F446_MODEL_AI/Drivers/CMSIS/Include" -I"C:/Users/Administrateur/Desktop/maram/master 1 s1/projet/stm32-tinyml-energy-benchmark/stm32 f446/STM32_F446_MODEL_AI/Middlewares" -I"C:/Users/Administrateur/Desktop/maram/master 1 s1/projet/stm32-tinyml-energy-benchmark/stm32 f446/STM32_F446_MODEL_AI/Middlewares/ST/AI/Inc" -I"C:/Users/Administrateur/Desktop/maram/master 1 s1/projet/stm32-tinyml-energy-benchmark/stm32 f446/STM32_F446_MODEL_AI/Middlewares/ST/AI/Misc/Inc" -I"C:/Users/Administrateur/Desktop/maram/master 1 s1/projet/stm32-tinyml-energy-benchmark/stm32 f446/STM32_F446_MODEL_AI/AI/App" -O0 -ffunction-sections -fdata-sections -Wall -fstack-usage -fcyclomatic-complexity -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" --specs=nano.specs -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -o "$@"

clean: clean-AI-2f-App

clean-AI-2f-App:
	-$(RM) ./AI/App/network.cyclo ./AI/App/network.d ./AI/App/network.o ./AI/App/network.su ./AI/App/network_data.cyclo ./AI/App/network_data.d ./AI/App/network_data.o ./AI/App/network_data.su ./AI/App/user_init.cyclo ./AI/App/user_init.d ./AI/App/user_init.o ./AI/App/user_init.su

.PHONY: clean-AI-2f-App

