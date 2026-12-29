#include <stdio.h>
#include <inttypes.h>

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "led.h"
#include "mfrc522.h"

#define LED_GPIO            GPIO_NUM_2

#define RFID_TASK_SIZE      4096
#define RFID_TASK_PRIORITY  5
#define RFID_QUEUE_LENGTH   4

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
    led_set_pattern(LED_PATTERN_STATIC);

    // Static so it remains valid for as long as the RFID task runs
    static rfid_input_t rfid_input;
    rfid_input.queue = xQueueCreate(RFID_QUEUE_LENGTH, sizeof(rfid_data_t));
    if (rfid_input.queue == NULL) {
        printf("Failed to create RFID queue\n");
        return;
    }

    if (xTaskCreate(rfid_task, "RFID_TASK", RFID_TASK_SIZE, &rfid_input,
                    RFID_TASK_PRIORITY, NULL) != pdPASS) {
        printf("Failed to create RFID task\n");
        return;
    }

    uint64_t first_uid = 0;
    uint64_t second_uid = 0;
    int saved_count = 0;    // Saved tags, max 2 until reset
    rfid_data_t data;

    while(1) {

        if (xQueueReceive(rfid_input.queue, &data, portMAX_DELAY) != pdPASS) {
            continue;
        }

        printf("Tag read: %08" PRIX64 "\n", data.uid);

        if (saved_count == 0) {
            // First tag: save it and show blue
            first_uid = data.uid;
            saved_count = 1;
            led_set_blue();
        } else if (data.uid == first_uid) {
            led_set_blue();
        } else if (saved_count == 1) {
            // Second, different tag: save it and show red
            second_uid = data.uid;
            saved_count = 2;
            led_set_red();
        } else if (data.uid == second_uid) {
            led_set_red();
        }
        // Any other tag is ignored
    }
}