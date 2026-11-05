#include "DebugSerial.h"
#include "Version.h"
#include <delaybusywait.h>
#include <peripherals/Adc.h>
#include <peripherals/Dma.h>
#include <peripherals/GpioPin.h>
#include <startup-hooks.h>
#include <utils/Timekeeping.h>

void USART1_IRQHandler(void) {
   debugSerial.handleInterrupt();
}

int main() {
   debugSerial.initialize();
   debugSerial.println("ADC DMA Example " VERSION_STRING
                       " (GCC " STR(__GNUC__) "." STR(__GNUC_MINOR__) "." STR(__GNUC_PATCHLEVEL__) ")");
   debugSerial.println("System clock: %u Hz", SystemCoreClock);
   debugSerial.flush();
   volatile uint16_t values[2]{};


   // Configure the IO for analog input
   hw::GpioPin adcIO(GPIOD, 4);
   adcIO.configure(hw::GpioPin::Mode::Analog);

   // DMA configuration
   // Channel 1 is for the ADC
   Dma::Channel adcDmaChannel(DMA1, 1);
   // Disable before configuration
   adcDmaChannel.disable();
   // High priority
   adcDmaChannel.setPriority(Dma::ChannelPriority::high);
   // Configure the channel to copy 16 bit words from the adc to the memory, increasing the memory address after the conversion
   adcDmaChannel.configure(const_cast<uint32_t *>(&(ADC1->RDATAR)), const_cast<uint16_t *>(values), Dma::DataSize::Size16Bits,
                           Dma::DataSize::Size16Bits, Dma::Direction::PeripheralToMemory, true, false);
   // Memory block is 2 words large
   adcDmaChannel.setDataCount(2);
   // Circular conversion -> keep going
   adcDmaChannel.setCircular(true);

   // ADC configuration

   // Configure the ADC clock divider
   // Main clock div 4 -> 12MHz
   Adc::setClockDivider(Adc::ClockDivider::div4);
   Adc adc(ADC1);
   // Reset the ADC to the default state
   adc.reset();
   // Add the 2 channels
   adc.configureRegularChannel(0, Adc::Channel::CH7_PD4);
   adc.configureRegularChannel(1, Adc::Channel::CH8_Vref);
   // Use 2 channels for regular conversion
   adc.setRegularConversionCount(2);
   // Set the sampling time for the 2 channels
   adc.setSamplingTime(Adc::Channel::CH7_PD4, Adc::SamplingCycles::ADCSampling241);
   adc.setSamplingTime(Adc::Channel::CH8_Vref, Adc::SamplingCycles::ADCSampling241);
   // Enable ADC DMA triggering
   adc.enableDMA();
   // Enable scan conversion
   adc.enableScanConversion();
   // Enable continuous conversion
   adc.enableContinuousConversion();
   // Set software conversion trigger
   adc.setRegularConversionTrigger(Adc::RegularTrigger::SWSTART);
   // Enable before calibration
   adc.enable();
   // Calibrate the ADC
   adc.calibrate();

   // Enable the DMA channel
   adcDmaChannel.enable();

   // Start the conversion
   adc.start();
   while(true) {
      debugSerial.println("ADC values: %lu, %lu", static_cast<uint32_t>(values[0]), static_cast<uint32_t>(values[1]));
      delaymS(500);
   }
}

void os_startup_initialize_hardware_early(void) {
   SystemInit();
   SetSysClockTo_48MHz_HSI();
}

void os_startup_initialize_hardware() {
   SystemCoreClock = 48000000;
   SysTick_Config(SystemCoreClock / 1000); /* 1ms config */
   // Enable peripheral clocks
   RCC->APB2PCENR |= (RCC_IOPAEN | RCC_IOPCEN | RCC_IOPDEN | RCC_ADC1EN | RCC_AFIOEN | RCC_USART1EN);
   RCC->AHBPCENR |= RCC_DMA1EN;
}