#include "pico/stdlib.h"
#include "pico/time.h"
#include "pico/cyw43_arch.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"

void SetLED(bool ledStatus) {
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, ledStatus ? 1 : 0);
}

void LedOn() {
    SetLED(true);
}

void LedOff() {
    SetLED(false);
}

void BlinkOnce(int duration = 500) {
    LedOn();
    sleep_ms(duration);
    LedOff();
    sleep_ms(duration); 
}

enum class ButtonInput {
    LongPress, ShortPress, Invalid
};

enum class ButtonStatus {
    Pressed, NotPressed, Invalid
};

enum class Operation {
    Plus, Times, Minus, Division, Invalid
};

// This example blinks the Pico LED when the BOOTSEL button is pressed.
//
// Picoboard has a button attached to the flash CS pin, which the bootrom
// checks, and jumps straight to the USB bootcode if the button is pressed
// (pulling flash CS low). We can check this pin in by jumping to some code in
// SRAM (so that the XIP interface is not required), floating the flash CS
// pin, and observing whether it is pulled low.
//
// This doesn't work if others are trying to access flash at the same time,
// e.g. XIP streamer, or the other core.

ButtonStatus __no_inline_not_in_flash_func(GetBootselButton)() {
    const uint CS_PIN_INDEX = 1;

    // Must disable interrupts, as interrupt handlers may be in flash, and we
    // are about to temporarily disable flash access!
    uint32_t flags = save_and_disable_interrupts();

    // Set chip select to Hi-Z
    hw_write_masked(&ioqspi_hw->io[CS_PIN_INDEX].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);

    // Note we can't call into any sleep functions in flash right now
    for (volatile int i = 0; i < 1000; ++i);

    // The HI GPIO registers in SIO can observe and control the 6 QSPI pins.
    // Note the button pulls the pin *low* when pressed.
    #define CS_BIT SIO_GPIO_HI_IN_QSPI_CSN_BITS
    ButtonStatus button_state = (!(sio_hw->gpio_hi_in & CS_BIT)) ? ButtonStatus::Pressed : ButtonStatus::NotPressed;

    // Need to restore the state of chip select, else we are going to have a
    // bad time when we return to code in flash!
    hw_write_masked(&ioqspi_hw->io[CS_PIN_INDEX].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);

    restore_interrupts(flags);

    return button_state;
}

ButtonInput GetButtonInput() {
    
    ButtonStatus lastButtonStatus = ButtonStatus::Invalid;

    absolute_time_t pressedTime = 0;
    absolute_time_t releasedTime = 0;
    ButtonInput inputToReturn = ButtonInput::Invalid;

    bool doLoop = true;
    while (doLoop){
        ButtonStatus currentButtonStatus = GetBootselButton();

        switch (currentButtonStatus) {
            case ButtonStatus::Pressed:
                if (lastButtonStatus == ButtonStatus::NotPressed) {
                    pressedTime = get_absolute_time();
                }
                break;
            case ButtonStatus::NotPressed:
                if (lastButtonStatus == ButtonStatus::Pressed) {
                    releasedTime = get_absolute_time();
                }
                break;
            default:
                break;
        }

        int64_t timeDifference = absolute_time_diff_us (pressedTime, releasedTime);

        if (pressedTime > 0 && releasedTime > 0 && timeDifference > 0) {
            doLoop = false;
            if (timeDifference > 1000000) {
                inputToReturn = ButtonInput::LongPress;
            }
            else {
                inputToReturn = ButtonInput::ShortPress;
            }
        }

        lastButtonStatus = currentButtonStatus;
    }

    return inputToReturn;
}

int GetOperator() {
    int currentNumber = 0; 
    while (true) {
        ButtonInput input = GetButtonInput();
        if (input == ButtonInput::ShortPress) {
            currentNumber = currentNumber + 1;
        }
        else if (input == ButtonInput::LongPress) {
            BlinkOnce();
            break;
        }
    }

    return currentNumber;
}

Operation GetOperation() {
    int currentNumber = 0; 
    Operation selectedOperation = Operation::Invalid;
    while (true) {
        ButtonInput input = GetButtonInput();
        if (input == ButtonInput::ShortPress) {
            currentNumber = currentNumber + 1;
        }
        else if (input == ButtonInput::LongPress) {
            BlinkOnce();
            break;
        }
    }

    switch (currentNumber) {
        case 0:
            selectedOperation = Operation::Invalid;
            break;
        case 1:
            selectedOperation = Operation::Plus;
            break;
        case 2:
            selectedOperation = Operation::Times;
            break;
        case 3:
            selectedOperation = Operation::Minus;
            break;
        case 4:
            selectedOperation = Operation::Division;
            break;
        default:
            break;
    }

    return selectedOperation;
}

int main() {
    stdio_init_all();

    if (cyw43_arch_init()) {
        printf("Wi-Fi init failed");
        return -1;
    }

    while (true) {
        int operator1 = GetOperator();
        Operation selectedOperation = GetOperation();
        int operator2 = GetOperator();

        sleep_ms(2000);

        int result = 0;
        switch (selectedOperation) {
            case Operation::Plus:
                result = operator1 + operator2;
                break;
            case Operation::Times:
                result = operator1 * operator2;
                break;
            case Operation::Minus:
                result = operator1 - operator2;
                break;
            case Operation::Division:
                result = operator1 / operator2;
                break;
            default:
                break;
        }

        for (int i = 0; i < result; i++) {
            BlinkOnce();
        }

        for (int i = 0; i > result; i--) {
            BlinkOnce(200);
        }
    }
    return 0;
}