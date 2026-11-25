#include "mfrc522.h"

#include "driver/spi_master.h"
#include "freertos/queue.h"
#include "driver/gpio.h"

#define RFID_PIN_CS     GPIO_NUM_15
#define RFID_PIN_MISO   GPIO_NUM_12
#define RFID_PIN_MOSI   GPIO_NUM_13
#define RFID_PIN_SCLK   GPIO_NUM_14
#define RFID_PIN_IRQ    0
#define RFID_PIN_RST    0
#define RFID_SPI_HOST   SPI2_HOST

#define SPI_CLOCK_HZ    1000000     // Up to 10MHz is supported
#define SPI_BUF_SIZE    32

static spi_device_handle_t spi_handle;
static TaskHandle_t rfid_task_handle = NULL;

typedef struct {
    QueueHandle_t queue;
} rfid_input_t;

typedef struct {
    uint64_t uuid;
    char *name;
} rfid_data_t;

static int spi_transfer(uint8_t addr, uint8_t *data, uint8_t num_bytes, bool write, uint8_t *rx_buf) {

    uint8_t tx_buf[num_bytes + 1];
    tx_buf[0] = (addr << 1U) | ((write == true) ? 1U : 0U);

    for (int i = 0; i < num_bytes; ++i) {
        tx_buf[i + 1] = data[i];
    }

    spi_transaction_t spi_package = {
        .length    = sizeof(tx_buf) * 8,
        .tx_buffer = tx_buf,
        .rx_buffer = rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_handle, &spi_package));
    return 0;
}

static int rfid_set_config(void){

    spi_bus_config_t bus_config = {
        .mosi_io_num = RFID_PIN_MOSI,
        .miso_io_num = RFID_PIN_MISO,
        .sclk_io_num = RFID_PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = SPI_BUF_SIZE,
    };
    esp_err_t ret = spi_bus_initialize(RFID_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO);
    ESP_ERROR_CHECK(ret);

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = SPI_CLOCK_HZ,
        .mode           = 0,
        .spics_io_num   = RFID_PIN_CS,
        .queue_size     = 1,
    };
    ret = spi_bus_add_device(RFID_SPI_HOST, &dev_cfg, &spi_handle);
    ESP_ERROR_CHECK(ret);
    return 0;
}

void rfid_task(void *arg) {
    if (rfid_set_config() != 0) {
        vTaskDelete(NULL);
        return;
    } 

    rfid_input_t *args = (rfid_input_t *)arg;

    for ( ;; ) {
        // poll for new input data

        // if new data = true

        // Extract UUID

        // Extract Name if present

        // Add new data to shared queue

        vTaskDelay(1000);
    }
}

/*
Example spi:
    uint8_t tx_buf[SPI_BUF_SIZE] = {
        0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
        0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF,
    };
    uint8_t rx_buf[SPI_BUF_SIZE];

    memset(rx_buf, 0, sizeof(rx_buf));

    spi_transaction_t trans = {
        .length    = sizeof(tx_buf) * 8,    // Unit is bits
        .tx_buffer = tx_buf,
        .rx_buffer = rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(dev_handle, &trans));
*/