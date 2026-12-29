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

// This task is the only one reading from spi
static spi_device_handle_t spi_handle;

static int spi_read_reg(uint8_t addr, uint8_t *data) {
    if (!data) return -1;

    uint8_t reg_tx_buf[2] = {(1U << 7) | ((addr & 0x3F) << 1U), 0U};
    uint8_t reg_rx_buf[2] = {0};

    spi_transaction_t spi_package = {
        .length    = 2 * 8,
        .tx_buffer = reg_tx_buf,
        .rx_buffer = reg_rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_handle, &spi_package));
    *data = reg_rx_buf[1];
    return 0;
}

static int spi_write_reg(uint8_t addr, uint8_t data) {

    uint8_t reg_tx_buf[2] = {((addr & 0x3F) << 1U), data};
    uint8_t reg_rx_buf[2] = {0};

    spi_transaction_t spi_package = {
        .length    = 2 * 8,
        .tx_buffer = reg_tx_buf,
        .rx_buffer = reg_rx_buf,
    };

    ESP_ERROR_CHECK(spi_device_polling_transmit(spi_handle, &spi_package));
    return 0;
}

static int spi_set_bitmask(uint8_t addr, uint8_t mask) {
    uint8_t temp = 0U;
    spi_read_reg(addr, &temp);
    spi_write_reg(addr, temp | mask);
    return 0;
}

static int spi_reset_bitmask(uint8_t addr, uint8_t mask) {
    uint8_t temp = 0U;
    spi_read_reg(addr, &temp);
    spi_write_reg(addr, temp & ~(mask));
    return 0;
}

static int spi_connection_test(void) {
    // Test SPI connetion by reading version number
    uint8_t temp = 0U;
    spi_read_reg(0x37, &temp);

    /* From datasheet:  MFRC522 version 1.0 software version is: 91h.
                        MFRC522 version 2.0 software version is: 92h.
                        */
    if ((temp & 0xF0) != 0x90) return -1;

    return 0;
}

static int rfid_self_test(void) {
    // perform mfrc522 self test
    return -1;
}

static int spi_config(void) {

    spi_bus_config_t bus_config = {
        .mosi_io_num = RFID_PIN_MOSI,
        .miso_io_num = RFID_PIN_MISO,
        .sclk_io_num = RFID_PIN_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = SPI_BUF_SIZE,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(RFID_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = SPI_CLOCK_HZ,
        .mode           = 0,
        .spics_io_num   = RFID_PIN_CS,
        .queue_size     = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(RFID_SPI_HOST, &dev_cfg, &spi_handle));

    if (spi_connection_test() != 0) {
        return -1;
    }

    return 0;
}

static void spi_deconfig(void) {
    spi_bus_remove_device(spi_handle);
    spi_bus_free(RFID_SPI_HOST);
}

// This function configures the registers to communicate with ISO-14443 Type A devices 
int rfid_reg_config(void) {

    // Reset device
    spi_write_reg(0x01, 0x0F);

    // Poll the ready bit
    uint8_t ret_data = 0;
    for (int timeout = 50; ; --timeout) {
        if (timeout < 0) return -1;

        vTaskDelay(pdMS_TO_TICKS(10));

        if (spi_read_reg(0x01, &ret_data) != 0) return -1;

        if ((ret_data & 0x10) == 0) {
            break;
        }
    }

    // Register reset values are assumed after this point 
    
    // Set end of transmission timer
    spi_write_reg(0x2A, 0x80);
    spi_write_reg(0x2B, 0xA9);
    spi_write_reg(0x2C, 0x03);
    spi_write_reg(0x2D, 0xE8);

    // Set 100% ASK
    if (spi_write_reg(0x15, 0x40) != 0) return -1;
    
    // Set CRC mode according to ISO 14443-A requirement
    if (spi_write_reg(0x11, 0x3D) != 0) return -1;

    // Antenna on
    if (spi_write_reg(0x14, 0x83) != 0) return -1;
    
    return 0;
}

int rfid_mfrc_error_check(void) {
    uint8_t control_reg, error_reg;
    spi_read_reg(0x0C, &control_reg);
    spi_read_reg(0x06, &error_reg);

    if (control_reg & 0x07) {
        // Invalid bit error
        return -(control_reg & 0x07);
    }

    if (error_reg & 0x13) {
        // Misc error
        return -(error_reg & 0x13);
    }

    return 0;
}

int rfid_transceive(uint8_t *tx, int tx_len, uint8_t last_bits, uint8_t *rx, int rx_max){

    spi_write_reg(0x01, 0x00);          // Set idle
    spi_write_reg(0x04, 0x7F);          // Clear IRQ flags
    spi_write_reg(0x0A, 0x80);          // Flush FIFO

    // Write transceive command to FIFO
    for (int i = 0; i < tx_len; ++i) {
        spi_write_reg(0x09, tx[i]);
    }

    spi_write_reg(0x0D, last_bits);
    spi_write_reg(0x01, 0x0C);          // Transceive command
    spi_set_bitmask(0x0D, 0x80);        // StartSend command

    uint8_t irq = 0;
    for (int timeout = 50; timeout > 0; --timeout) {
        vTaskDelay(pdMS_TO_TICKS(1));
        spi_read_reg(0x04, &irq);       // Wait for end of received data detected
        if ((irq & 0x21) != 0) break;
    }
    
    spi_reset_bitmask(0x0D, 0x80);      // Stop transceive
    if (!(irq & 0x20)) return -1;       // no reply

    if (rfid_mfrc_error_check() != 0) return -1;

    uint8_t num_bytes = 0;
    spi_read_reg(0x0A, &num_bytes);
    if (num_bytes > rx_max) return -1;

    for (int i = 0; i < num_bytes; ++i) {
        spi_read_reg(0x09, &rx[i]);
    }

    return num_bytes;
}

int rfid_send_command_reqa(void) {
    uint8_t cmd = 0x26;
    uint8_t atqa[2];
    return (rfid_transceive(&cmd, 1, 7, atqa, 2) == 2) ? 0 : -1;
}

int rfid_send_command_anticollision(uint64_t *uid) {
    if (uid == NULL) return -1;

    // TODO: Calculate checksum to validate
    // Does this work will all types of RFID cards?
    uint8_t cmd[2] = {0x93, 0x20};
    uint8_t ret_buf[5];
    if (rfid_transceive(cmd, 2, 0, ret_buf, 5) != 5) return -1;

    // Calculate checksum for 4 bytes
    if ((ret_buf[0] ^ ret_buf[1] ^ ret_buf[2] ^ ret_buf[3]) != ret_buf[4]) return -1;

    *uid = 0;
    for (int i = 0; i < 4; ++i) {
        *uid = (*uid << 8) | ret_buf[i];
    }

    return 0;
}

void rfid_task(void *arg) {
    if (spi_config() != 0) {
        vTaskDelete(NULL);
        return;
    }

    if (rfid_reg_config() != 0) {
        spi_deconfig();
        vTaskDelete(NULL);
        return;
    }

    rfid_input_t *args = (rfid_input_t *)arg;
    if (!args->queue) {
        spi_deconfig();
        vTaskDelete(NULL);
        return;
    }

    for ( ;; ) {

        vTaskDelay(pdMS_TO_TICKS(200));

        rfid_data_t new_data = {0};

        // poll for new input data
        if (rfid_send_command_reqa() != 0) {
            continue;
        }

        // Extract UID
        if (rfid_send_command_anticollision(&(new_data.uid)) != 0) {
            continue;
        }

        // Extract Name if present

        // Add new data to shared queue
        if (xQueueSend(args->queue, &new_data, pdMS_TO_TICKS(10)) != pdPASS) {
            // queue is full
        }
    }
}