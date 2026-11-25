#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "led.h"
#include "mfrc522.h"

#define LED_GPIO GPIO_NUM_2

void app_main() {

    const gpio_config_t gpio2_config = {
        .pin_bit_mask = (1UL << LED_GPIO),   // Bitmask for GPIO 2
        .mode = GPIO_MODE_OUTPUT,              // Output mode
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    gpio_config(&gpio2_config);

    printf("Test Serial Output Message\n");

    TaskHandle_t led_handle = NULL;
    xTaskCreate(led_task, "LED_TASK", LED_TASK_SIZE, NULL, LED_TASK_PRIORITY, &led_handle);

    vTaskDelay(1000); // Temporary delay to wait for task init

    led_set_green();
    led_pattern_t led_pattern = LED_PATTERN_PULSING;
    led_set_pattern(led_pattern);

    while(1) {

        vTaskDelay(pdMS_TO_TICKS(5000));

        led_set_red();
        led_pattern = LED_PATTERN_PULSING;
        led_set_pattern(led_pattern);

        vTaskDelay(pdMS_TO_TICKS(5000));

        led_set_blue();
        led_pattern = LED_PATTERN_FLASHING;
        led_set_pattern(led_pattern);

        vTaskDelay(pdMS_TO_TICKS(5000));

        led_set_green();
        led_pattern = LED_PATTERN_STATIC;
        led_set_pattern(led_pattern);

    }
}